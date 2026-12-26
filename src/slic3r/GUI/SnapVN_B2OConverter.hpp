#ifndef slic3r_GUI_SnapVN_B2OConverter_hpp_
#define slic3r_GUI_SnapVN_B2OConverter_hpp_

#include <miniz.h>
#include <nlohmann/json.hpp>
#include <boost/filesystem.hpp>
#include <boost/nowide/cstdio.hpp>
#include <boost/nowide/convert.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace Slic3r {
namespace SnapVN {

struct B2OOptions {
    std::string nozzle_label = "0.4";
    std::string print_preset = ""; // empty = auto-pick nearest U1 preset from source layer_height
    bool        recenter_bed = true;
    bool        drop_foreign_cache = true;
    bool        clamp_limits = true;
    bool        pad_4_toolheads = true;
    bool        remap_brim_and_nozzle = true;
    bool        inject_anti_break_tower = true;
};

struct B2OInspectInfo {
    bool        needs_convert = false;
    bool        already_u1 = false;
    bool        has_project_config = false;
    std::string detected_source = "Unknown 3MF";
    std::string printer_model = "";
    std::string detected_nozzle = "0.4";
    double      layer_height = 0.20;
    double      bed_cx = 128.0;
    double      bed_cy = 128.0;
    size_t      filament_count = 0;
    size_t      paint_tag_count = 0;
};

struct B2OReport {
    bool        converted = false;
    bool        already_u1 = false;
    std::string detected_source = "unknown";
    std::string nozzle_label = "0.4";
    std::string target_printer_preset = "Snapmaker U1 (0.4 nozzle)";
    std::string target_print_preset = "0.20mm Standard @Snapmaker U1 (0.4 nozzle)";
    double      layer_height = 0.20;
    double      shift_dx = 0.0;
    double      shift_dy = 0.0;
    size_t      dropped_files = 0;
    size_t      preserved_paint_tags = 0;
    size_t      source_filaments = 0;
    size_t      padded_filaments = 0;
    size_t      clamped_limits = 0;
    bool        remapped_brim = false;
    std::string error;
};

/**
 * any2orca: Removes Bambu-only nozzle variant selection keys and restores
 * Snapmaker Orca 2.4.3's 4-toolhead "standard" spelling so mis-sized arrays never crash.
 */
inline void strip_bambu_only_nozzle_variant_keys(nlohmann::json& cfg) {
    cfg.erase("nozzle_volume_type");
    cfg.erase("default_nozzle_volume_type");
    cfg["nozzle_volume_type"] = nlohmann::json::array({ "standard", "standard", "standard", "standard" });
}

/**
 * any2orca: Bambu Studio writes "brim_ears" for Painted brim mode, whereas Orca/Snapmaker Orca
 * uses "brim_ears" for automatic Mouse Ear. Remap "brim_ears" -> "painted".
 */
inline bool remap_brim_type(nlohmann::json& cfg) {
    if (cfg.contains("brim_type") && cfg["brim_type"].is_string() &&
        cfg["brim_type"].get<std::string>() == "brim_ears") {
        cfg["brim_type"] = "painted";
        return true;
    }
    return false;
}

/**
 * any2orca: Caps speeds & accelerations to Snapmaker U1 machine limits
 * (500 mm/s X/Y, 10000 mm/s^2 extruding, 15000 mm/s^2 travel). Leaves "%" and "nil" untouched.
 */
inline size_t clamp_to_machine_limits(nlohmann::json& cfg) {
    static const std::vector<std::string> speed_keys = {
        "outer_wall_speed", "inner_wall_speed", "sparse_infill_speed", "internal_solid_infill_speed",
        "top_surface_speed", "gap_infill_speed", "bridge_speed", "support_speed", "support_interface_speed",
        "ironing_speed", "initial_layer_speed", "initial_layer_infill_speed",
        "overhang_1_4_speed", "overhang_2_4_speed", "overhang_3_4_speed", "overhang_4_4_speed",
        "skirt_speed", "travel_speed"
    };
    static const std::vector<std::string> accel_keys = {
        "default_acceleration", "outer_wall_acceleration", "inner_wall_acceleration",
        "top_surface_acceleration", "initial_layer_acceleration", "bridge_acceleration",
        "sparse_infill_acceleration", "internal_solid_infill_acceleration"
    };

    size_t clamped = 0;
    auto clamp_val = [&](nlohmann::json& v, double limit) {
        if (!v.is_string()) return;
        const std::string s = v.get<std::string>();
        if (s.empty() || s.back() == '%' || s == "nil") return;
        try {
            const double n = std::stod(s);
            if (std::isfinite(n) && n > limit) {
                v = std::to_string(static_cast<int>(limit));
                clamped++;
            }
        } catch (...) {}
    };

    auto apply_group = [&](const std::vector<std::string>& keys, double limit) {
        for (const auto& k : keys) {
            if (!cfg.contains(k)) continue;
            auto& val = cfg[k];
            if (val.is_array()) {
                for (auto& el : val) clamp_val(el, limit);
            } else {
                clamp_val(val, limit);
            }
        }
    };

    apply_group(speed_keys, 500.0);
    apply_group(accel_keys, 10000.0);
    apply_group({ "travel_acceleration" }, 15000.0);
    return clamped;
}

/**
 * any2orca: Force every filament slot's diameter to 1.75 mm (prevents 2.85mm under-extrusion).
 */
inline void set_filament_diameter_u1(nlohmann::json& cfg, size_t slot_count) {
    if (slot_count < 1) return;
    nlohmann::json arr = nlohmann::json::array();
    for (size_t i = 0; i < slot_count; ++i) arr.push_back("1.75");
    cfg["filament_diameter"] = arr;
}

/**
 * any2orca: Map source filament types/names to exact Snapmaker Orca 2.4.3 system U1 preset names
 * so files bind cleanly to system presets instead of "Project-inside presets".
 */
inline void map_filament_presets_to_u1(nlohmann::json& cfg, const std::string& nozzle_label) {
    if (!cfg.contains("filament_colour") || !cfg["filament_colour"].is_array()) return;
    const size_t n = cfg["filament_colour"].size();
    nlohmann::json mapped_ids = nlohmann::json::array();

    auto pick_u1_filament = [&](const std::string& raw) -> std::string {
        std::string u = raw;
        std::transform(u.begin(), u.end(), u.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        if (u.find("PA-CF") != std::string::npos || u.find("PA6-CF") != std::string::npos) return "Generic PA-CF @U1 " + nozzle_label + " nozzle";
        if (u.find("PCTG") != std::string::npos) return "Generic PCTG @U1 " + nozzle_label + " nozzle";
        if (u.find("PETG") != std::string::npos) return "Generic PETG @U1 " + nozzle_label + " nozzle";
        if (u.find("BVOH") != std::string::npos) return "Generic BVOH @U1 " + nozzle_label + " nozzle";
        if (u.find("ASA") != std::string::npos)  return "Generic ASA @U1 " + nozzle_label + " nozzle";
        if (u.find("ABS") != std::string::npos)  return "Generic ABS @U1 " + nozzle_label + " nozzle";
        if (u.find("TPU") != std::string::npos)  return "Generic TPU @U1 " + nozzle_label + " nozzle";
        if (u.find("PC") != std::string::npos)   return "Generic PC @U1 " + nozzle_label + " nozzle";
        if (u.find("PA") != std::string::npos)   return "Generic PA @U1 " + nozzle_label + " nozzle";
        return "Generic PLA @U1 " + nozzle_label + " nozzle";
    };

    for (size_t i = 0; i < n; ++i) {
        std::string hint;
        if (cfg.contains("filament_type") && cfg["filament_type"].is_array() && i < cfg["filament_type"].size() && cfg["filament_type"][i].is_string()) {
            hint = cfg["filament_type"][i].get<std::string>();
        } else if (cfg.contains("filament_settings_id") && cfg["filament_settings_id"].is_array() && i < cfg["filament_settings_id"].size() && cfg["filament_settings_id"][i].is_string()) {
            hint = cfg["filament_settings_id"][i].get<std::string>();
        }
        mapped_ids.push_back(pick_u1_filament(hint));
    }
    cfg["filament_settings_id"] = mapped_ids;
}

inline std::string url_decode_basic(const std::string& enc) {
    std::string dec;
    dec.reserve(enc.size());
    for (size_t i = 0; i < enc.size(); ++i) {
        if (enc[i] == '%' && i + 2 < enc.size()) {
            char hex[3] = { enc[i + 1], enc[i + 2], '\0' };
            char* endp = nullptr;
            long val = std::strtol(hex, &endp, 16);
            if (endp == hex + 2) {
                dec.push_back(static_cast<char>(val));
                i += 2;
                continue;
            }
        }
        dec.push_back(enc[i]);
    }
    return dec;
}

/**
 * Parse "Open in Bambu Studio" deep links:
 * bambustudio://, bambustudioopen://, orcaslicer://, snapmakerslicer://, or direct .3mf HTTP(S) URL.
 */
inline std::string parse_bambustudio_url(const std::string& raw_url) {
    if (raw_url.empty()) return "";
    std::string lower = raw_url;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    const bool is_http = (lower.rfind("http://", 0) == 0 || lower.rfind("https://", 0) == 0);
    if (is_http && lower.find(".3mf") != std::string::npos) {
        return raw_url;
    }

    const bool is_deep =
        lower.rfind("bambustudio://", 0) == 0 ||
        lower.rfind("bambustudioopen://", 0) == 0 ||
        lower.rfind("orcaslicer://", 0) == 0 ||
        lower.rfind("snapmakerslicer://", 0) == 0 ||
        lower.rfind("snapmaker-orca://", 0) == 0 ||
        lower.rfind("snapmaker_orca://", 0) == 0;
    if (!is_deep) return "";

    for (const char* key : { "file=", "url=", "model_url=" }) {
        const size_t pos = lower.find(key);
        if (pos == std::string::npos) continue;
        const size_t start = pos + std::strlen(key);
        std::string enc = raw_url.substr(start);
        const size_t amp = enc.find('&');
        if (amp != std::string::npos) enc = enc.substr(0, amp);
        return url_decode_basic(enc);
    }

    // MakerWorld bambustudioopen:// often embeds the HTTP(S) URL directly after the scheme (no ?file= param)
    if (lower.rfind("bambustudioopen://", 0) == 0) {
        const std::string tail = url_decode_basic(raw_url.substr(std::strlen("bambustudioopen://")));
        std::string tail_low = tail;
        std::transform(tail_low.begin(), tail_low.end(), tail_low.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (tail_low.rfind("http://", 0) == 0 || tail_low.rfind("https://", 0) == 0) {
            return tail;
        }
    }
    return "";
}

/**
 * Inspects a .3mf archive without modifying it, returning source slicer, printer,
 * bed center, nozzle, layer height, filament count, and paint_color tag count.
 */
inline bool inspect_3mf_for_b2o(const std::string& path, B2OInspectInfo& info) {
    info = B2OInspectInfo{};
    FILE* fin = boost::nowide::fopen(path.c_str(), "rb");
    if (!fin)
        return false;
    mz_zip_archive zin{};
    if (!mz_zip_reader_init_cfile(&zin, fin, 0, 0)) {
        std::fclose(fin);
        return false;
    }

    const int cfg_idx = mz_zip_reader_locate_file(&zin, "Metadata/project_settings.config", nullptr, 0);
    if (cfg_idx < 0) {
        if (mz_zip_reader_locate_file(&zin, "Metadata/model_settings.config", nullptr, 0) >= 0 ||
            mz_zip_reader_locate_file(&zin, "Metadata/plate_1.json", nullptr, 0) >= 0) {
            info.needs_convert = true;
            info.detected_source = "Bambu / 3MF ngoại lai";
        }
    }
    if (cfg_idx >= 0) {
        info.has_project_config = true;
        size_t sz = 0;
        void* p = mz_zip_reader_extract_to_heap(&zin, static_cast<mz_uint>(cfg_idx), &sz, 0);
        if (p) {
            try {
                std::string raw(static_cast<const char*>(p), sz);
                auto cfg = nlohmann::json::parse(raw, nullptr, true, true);
                const std::string from_str = cfg.value("from", "");
                info.printer_model = cfg.value("printer_model", "");
                const std::string pid = cfg.value("printer_settings_id", "");
                std::string lower_pm = info.printer_model + " " + pid;
                std::transform(lower_pm.begin(), lower_pm.end(), lower_pm.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

                if (from_str == "Snapmakerslicer-Vietnam" ||
                    cfg.value("snapvn_converted", "") == "1" ||
                    lower_pm.find("snapmaker u1") != std::string::npos) {
                    info.already_u1 = true;
                    info.needs_convert = false;
                    info.detected_source = "Snapmaker U1";
                } else {
                    info.needs_convert = true;
                    if (lower_pm.find("bambu") != std::string::npos) info.detected_source = "Bambu Studio";
                    else if (lower_pm.find("creality") != std::string::npos) info.detected_source = "Creality Print";
                    else if (lower_pm.find("anycubic") != std::string::npos) info.detected_source = "Anycubic Slicer Next";
                    else if (lower_pm.find("prusa") != std::string::npos) info.detected_source = "PrusaSlicer";
                    else if (from_str == "OrcaSlicer") info.detected_source = "OrcaSlicer";
                    else if (!info.printer_model.empty()) info.detected_source = info.printer_model;
                    else info.detected_source = "3MF ngoại lai";
                }

                double noz = 0.4;
                if (cfg.contains("nozzle_diameter")) {
                    if (cfg["nozzle_diameter"].is_array() && !cfg["nozzle_diameter"].empty()) {
                        const auto& el = cfg["nozzle_diameter"][0];
                        if (el.is_string()) noz = std::stod(el.get<std::string>());
                        else if (el.is_number()) noz = el.get<double>();
                    } else if (cfg["nozzle_diameter"].is_string()) {
                        noz = std::stod(cfg["nozzle_diameter"].get<std::string>());
                    } else if (cfg["nozzle_diameter"].is_number()) {
                        noz = cfg["nozzle_diameter"].get<double>();
                    }
                }
                if (noz <= 0.25) info.detected_nozzle = "0.2";
                else if (noz <= 0.5) info.detected_nozzle = "0.4";
                else if (noz <= 0.7) info.detected_nozzle = "0.6";
                else info.detected_nozzle = "0.8";

                if (cfg.contains("layer_height")) {
                    const auto& lh = cfg["layer_height"];
                    if (lh.is_string()) info.layer_height = std::stod(lh.get<std::string>());
                    else if (lh.is_number()) info.layer_height = lh.get<double>();
                }

                if (cfg.contains("printable_area") && cfg["printable_area"].is_array() && !cfg["printable_area"].empty()) {
                    double max_x = 0.0, max_y = 0.0;
                    for (const auto& pt : cfg["printable_area"]) {
                        if (!pt.is_string()) continue;
                        const std::string s = pt.get<std::string>();
                        const size_t x_pos = s.find('x');
                        if (x_pos != std::string::npos) {
                            max_x = std::max(max_x, std::stod(s.substr(0, x_pos)));
                            max_y = std::max(max_y, std::stod(s.substr(x_pos + 1)));
                        }
                    }
                    if (max_x > 10.0 && max_y > 10.0) {
                        info.bed_cx = max_x * 0.5;
                        info.bed_cy = max_y * 0.5;
                    }
                }

                if (cfg.contains("filament_colour") && cfg["filament_colour"].is_array())
                    info.filament_count = cfg["filament_colour"].size();
            } catch (...) {}
            mz_free(p);
        }
    }

    if (info.needs_convert) {
        const mz_uint num_files = mz_zip_reader_get_num_files(&zin);
        for (mz_uint i = 0; i < num_files; ++i) {
            mz_zip_archive_file_stat st{};
            if (!mz_zip_reader_file_stat(&zin, i, &st) || st.m_is_directory) continue;
            const std::string ename(st.m_filename);
            if (ename.size() > 6 && ename.substr(ename.size() - 6) == ".model") {
                size_t sz = 0;
                void* p = mz_zip_reader_extract_to_heap(&zin, i, &sz, 0);
                if (p) {
                    const std::string_view sv(static_cast<const char*>(p), sz);
                    size_t pos = 0;
                    while ((pos = sv.find("paint_color=\"", pos)) != std::string_view::npos) {
                        info.paint_tag_count++;
                        pos += 13;
                    }
                    mz_free(p);
                }
            }
        }
    }

    mz_zip_reader_end(&zin);
    std::fclose(fin);
    return info.has_project_config || info.needs_convert;
}

/**
 * Broadened check: returns true for ANY .3mf with Metadata/project_settings.config
 * that is NOT already converted for Snapmaker U1 / Snapmakerslicer-Vietnam.
 */
inline bool is_foreign_3mf_needing_b2o(const std::string& path) {
    B2OInspectInfo info;
    inspect_3mf_for_b2o(path, info);
    return info.needs_convert && !info.already_u1;
}

/**
 * Matches any2orca's shouldDropFromBambu():
 * Strips Bambu/Creality cached slice results & embedded printer presets that cause
 * false "object too tall to slice" errors or incompatible G-code on Snapmaker U1.
 */
inline bool should_drop_from_bambu(const std::string& name) {
    if (name == "Metadata/filament_sequence.json" ||
        name == "Metadata/cut_information.xml") {
        return true;
    }
    static const std::regex p_plate_json(R"(^Metadata/plate_\d+\.json$)");
    static const std::regex p_plate_gcode(R"(^Metadata/plate_\d+\.gcode(\.md5)?$)");
    static const std::regex p_embedded_cfg(R"(^Metadata/(process|machine|filament)_settings_\d+\.config$)");
    static const std::regex p_stray_py(R"(^Metadata/.*\.py$)");
    static const std::regex p_stray_3mf(R"(^Metadata/.*\.3mf$)");

    return std::regex_match(name, p_plate_json) ||
           std::regex_match(name, p_plate_gcode) ||
           std::regex_match(name, p_embedded_cfg) ||
           std::regex_match(name, p_stray_py) ||
           std::regex_match(name, p_stray_3mf);
}

inline std::string fmt_num(double v) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(4) << v;
    std::string s = oss.str();
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s.empty() || s == "-0") return "0";
    return s;
}

/**
 * Recenter <item ... transform="... tx ty tz"> in 3D/3dmodel.model from source bed center to U1 (135, 135).
 */
inline std::string recenter_3dmodel_xml(const std::string& xml, double dx, double dy) {
    if (std::abs(dx) < 1e-4 && std::abs(dy) < 1e-4) return xml;
    static const std::regex re_item(R"((<item\b[^>]*\btransform=")([^"]+)("))");
    std::string out;
    out.reserve(xml.size() + 64);

    auto begin = std::sregex_iterator(xml.begin(), xml.end(), re_item);
    auto end = std::sregex_iterator();
    size_t last = 0;

    for (auto it = begin; it != end; ++it) {
        const auto& m = *it;
        out.append(xml, last, static_cast<size_t>(m.position(0)) - last);
        out.append(m.str(1));

        std::istringstream iss(m.str(2));
        std::vector<double> vals;
        double num = 0.0;
        while (iss >> num) vals.push_back(num);
        if (vals.size() == 12) {
            vals[9]  += dx;
            vals[10] += dy;
            for (size_t i = 0; i < 12; ++i) {
                if (i > 0) out.push_back(' ');
                out.append(fmt_num(vals[i]));
            }
        } else {
            out.append(m.str(2));
        }

        out.append(m.str(3));
        last = static_cast<size_t>(m.position(0) + m.length(0));
    }
    out.append(xml, last, xml.size() - last);
    return out;
}

/**
 * Recenter <assemble_item ... transform="... tx ty tz"> in Metadata/model_settings.config.
 */
inline std::string recenter_model_settings_xml(const std::string& xml, double dx, double dy) {
    if (std::abs(dx) < 1e-4 && std::abs(dy) < 1e-4) return xml;
    static const std::regex re_asm(R"((<assemble_item\b[^>]*\btransform=")([^"]+)("))");
    std::string out;
    out.reserve(xml.size() + 64);

    auto begin = std::sregex_iterator(xml.begin(), xml.end(), re_asm);
    auto end = std::sregex_iterator();
    size_t last = 0;

    for (auto it = begin; it != end; ++it) {
        const auto& m = *it;
        out.append(xml, last, static_cast<size_t>(m.position(0)) - last);
        out.append(m.str(1));

        std::istringstream iss(m.str(2));
        std::vector<double> vals;
        double num = 0.0;
        while (iss >> num) vals.push_back(num);
        if (vals.size() == 12) {
            vals[9]  += dx;
            vals[10] += dy;
            for (size_t i = 0; i < 12; ++i) {
                if (i > 0) out.push_back(' ');
                out.append(fmt_num(vals[i]));
            }
        } else {
            out.append(m.str(2));
        }

        out.append(m.str(3));
        last = static_cast<size_t>(m.position(0) + m.length(0));
    }
    out.append(xml, last, xml.size() - last);
    return out;
}

inline void parse_bed_center(const nlohmann::json& cfg, double& cx, double& cy) {
    cx = 128.0; // Default Bambu 256x256 center
    cy = 128.0;
    if (!cfg.contains("printable_area") || !cfg["printable_area"].is_array() || cfg["printable_area"].empty())
        return;

    double min_x = 1e9, max_x = -1e9, min_y = 1e9, max_y = -1e9;
    bool valid = false;
    for (const auto& pt : cfg["printable_area"]) {
        if (!pt.is_string()) continue;
        const std::string s = pt.get<std::string>();
        const size_t xp = s.find('x');
        if (xp == std::string::npos) continue;
        try {
            const double x = std::stod(s.substr(0, xp));
            const double y = std::stod(s.substr(xp + 1));
            min_x = std::min(min_x, x); max_x = std::max(max_x, x);
            min_y = std::min(min_y, y); max_y = std::max(max_y, y);
            valid = true;
        } catch (...) {}
    }
    if (valid && max_x > min_x && max_y > min_y) {
        cx = 0.5 * (min_x + max_x);
        cy = 0.5 * (min_y + max_y);
    }
}

inline double parse_double_value(const nlohmann::json& val, double fallback) {
    try {
        if (val.is_number()) return val.get<double>();
        if (val.is_string()) return std::stod(val.get<std::string>());
        if (val.is_array() && !val.empty()) return parse_double_value(val[0], fallback);
    } catch (...) {}
    return fallback;
}

inline std::string pick_nearest_u1_print_preset(const std::string& nozzle, double lh) {
    struct Tier { double lh; const char* name; };
    std::vector<Tier> tiers;
    if (nozzle == "0.2") {
        tiers = {
            { 0.08, "0.08mm High Quality @Snapmaker U1 (0.2 nozzle)" },
            { 0.10, "0.10mm High Quality @Snapmaker U1 (0.2 nozzle)" },
            { 0.12, "0.12mm Standard @Snapmaker U1 (0.2 nozzle)" },
        };
    } else if (nozzle == "0.6") {
        tiers = {
            { 0.18, "0.18mm Standard @Snapmaker U1 (0.6 nozzle)" },
            { 0.24, "0.24mm Standard @Snapmaker U1 (0.6 nozzle)" },
            { 0.30, "0.30mm Standard @Snapmaker U1 (0.6 nozzle)" },
        };
    } else if (nozzle == "0.8") {
        tiers = {
            { 0.24, "0.24mm Standard @Snapmaker U1 (0.8 nozzle)" },
            { 0.32, "0.32mm Standard @Snapmaker U1 (0.8 nozzle)" },
            { 0.40, "0.40mm Standard @Snapmaker U1 (0.8 nozzle)" },
        };
    } else {
        tiers = {
            { 0.08, "0.08mm Standard @Snapmaker U1 (0.4 nozzle)" },
            { 0.12, "0.12mm Standard @Snapmaker U1 (0.4 nozzle)" },
            { 0.16, "0.16mm Standard @Snapmaker U1 (0.4 nozzle)" },
            { 0.20, "0.20mm Standard @Snapmaker U1 (0.4 nozzle)" },
            { 0.24, "0.24mm Standard @Snapmaker U1 (0.4 nozzle)" },
            { 0.28, "0.28mm Standard @Snapmaker U1 (0.4 nozzle)" },
        };
    }
    const Tier* best = &tiers[0];
    double best_d = std::abs(lh - tiers[0].lh);
    for (const auto& t : tiers) {
        const double d = std::abs(lh - t.lh);
        if (d < best_d) { best_d = d; best = &t; }
    }
    return best->name;
}

/**
 * Pad filament arrays to at least `toolheads` (4 for Snapmaker U1) and rebuild flush volumes matrix.
 */
inline size_t pad_filaments_to_toolheads(nlohmann::json& cfg, size_t toolheads = 4) {
    if (!cfg.contains("filament_colour") || !cfg["filament_colour"].is_array())
        return 0;

    const size_t slot_count = cfg["filament_colour"].size();
    if (slot_count < 1 || slot_count >= toolheads) return 0;
    const size_t added = toolheads - slot_count;

    static const std::vector<std::string> palette = {
        "#FFFFFF", "#161616", "#00D2A0", "#F59E0B", "#38BDF8", "#EF4444", "#A78BFA", "#FB923C"
    };

    std::set<std::string> used;
    for (const auto& c : cfg["filament_colour"]) {
        if (c.is_string()) {
            std::string u = c.get<std::string>();
            std::transform(u.begin(), u.end(), u.begin(), [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
            used.insert(u);
        }
    }

    // Pad all common per-filament arrays
    for (auto it = cfg.begin(); it != cfg.end(); ++it) {
        if (!it.value().is_array()) continue;
        const std::string& k = it.key();
        const bool is_fil = (k.rfind("filament_", 0) == 0) ||
                            k == "nozzle_temperature" || k == "nozzle_temperature_initial_layer" ||
                            k == "hot_plate_temp" || k == "hot_plate_temp_initial_layer" ||
                            k == "textured_plate_temp" || k == "textured_plate_temp_initial_layer" ||
                            k == "fan_min_speed" || k == "fan_max_speed" ||
                            k == "overhang_fan_speed" || k == "close_fan_the_first_x_layers" ||
                            k == "pressure_advance" || k == "enable_pressure_advance" ||
                            k == "default_filament_colour";
        if (!is_fil) continue;

        auto& arr = it.value();
        if (arr.size() == slot_count) {
            const nlohmann::json last_val = arr.back();
            for (size_t i = 0; i < added; ++i) arr.push_back(last_val);
        } else if (arr.size() == slot_count * 2) {
            const nlohmann::json a0 = arr[arr.size() - 2];
            const nlohmann::json a1 = arr[arr.size() - 1];
            for (size_t i = 0; i < added; ++i) {
                arr.push_back(a0);
                arr.push_back(a1);
            }
        }
    }

    // Give padded filament_colour slots distinct unused colors
    size_t write_idx = slot_count;
    for (const auto& cand : palette) {
        if (write_idx >= toolheads) break;
        if (used.find(cand) == used.end()) {
            cfg["filament_colour"][write_idx++] = cand;
            used.insert(cand);
        }
    }

    // Resize flush_volumes_vector (2*N) and flush_volumes_matrix (N*N)
    if (cfg.contains("flush_volumes_vector") && cfg["flush_volumes_vector"].is_array() &&
        cfg["flush_volumes_vector"].size() == slot_count * 2) {
        auto& vec = cfg["flush_volumes_vector"];
        const nlohmann::json v0 = vec[0];
        const nlohmann::json v1 = vec[1];
        for (size_t i = 0; i < added; ++i) {
            vec.push_back(v0);
            vec.push_back(v1);
        }
    }
    if (cfg.contains("flush_volumes_matrix") && cfg["flush_volumes_matrix"].is_array() &&
        cfg["flush_volumes_matrix"].size() == slot_count * slot_count) {
        const auto old_mat = cfg["flush_volumes_matrix"];
        nlohmann::json new_mat = nlohmann::json::array();
        for (size_t r = 0; r < toolheads; ++r) {
            for (size_t c = 0; c < toolheads; ++c) {
                if (r < slot_count && c < slot_count) {
                    new_mat.push_back(old_mat[r * slot_count + c]);
                } else {
                    new_mat.push_back(r == c ? "0" : "240");
                }
            }
        }
        cfg["flush_volumes_matrix"] = new_mat;
    }

    return added;
}

inline void convert_project_settings_to_u1(nlohmann::json& cfg, B2OReport& report, const B2OOptions& opts = B2OOptions{}) {
    std::string pmodel = cfg.value("printer_model", "");
    std::string pid = cfg.value("printer_settings_id", "");
    std::string lower_pm = pmodel + " " + pid;
    std::transform(lower_pm.begin(), lower_pm.end(), lower_pm.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (lower_pm.find("snapmaker u1") != std::string::npos) {
        report.already_u1 = true;
        report.detected_source = "Snapmaker U1";
        return;
    }
    if (lower_pm.find("bambu") != std::string::npos) report.detected_source = "Bambu Studio";
    else if (lower_pm.find("creality") != std::string::npos) report.detected_source = "Creality Print";
    else if (lower_pm.find("anycubic") != std::string::npos) report.detected_source = "Anycubic Slicer Next";
    else if (lower_pm.find("prusa") != std::string::npos) report.detected_source = "PrusaSlicer";
    else if (cfg.value("from", "") == "OrcaSlicer") report.detected_source = "OrcaSlicer";
    else if (!pmodel.empty()) report.detected_source = pmodel;
    else report.detected_source = "Unknown 3MF";

    // Compute bed recentering shift from source bed center -> Snapmaker U1 (135, 135)
    double src_cx = 128.0, src_cy = 128.0;
    parse_bed_center(cfg, src_cx, src_cy);
    if (opts.recenter_bed) {
        report.shift_dx = 135.0 - src_cx;
        report.shift_dy = 135.0 - src_cy;
    } else {
        report.shift_dx = 0.0;
        report.shift_dy = 0.0;
    }

    // Nozzle diameter from options (or detected)
    if (!opts.nozzle_label.empty()) {
        report.nozzle_label = opts.nozzle_label;
    } else {
        double noz = 0.4;
        if (cfg.contains("nozzle_diameter")) noz = parse_double_value(cfg["nozzle_diameter"], 0.4);
        if (noz <= 0.25) report.nozzle_label = "0.2";
        else if (noz <= 0.5) report.nozzle_label = "0.4";
        else if (noz <= 0.7) report.nozzle_label = "0.6";
        else report.nozzle_label = "0.8";
    }

    report.layer_height = parse_double_value(cfg.value("layer_height", nlohmann::json("0.20")), 0.20);
    report.target_printer_preset = "Snapmaker U1 (" + report.nozzle_label + " nozzle)";
    report.target_print_preset = !opts.print_preset.empty()
        ? opts.print_preset
        : pick_nearest_u1_print_preset(report.nozzle_label, report.layer_height);

    // Strip source printer G-code & Bambu-only nozzle/LIDAR keys so Snorca uses native U1 defaults
    static const std::vector<std::string> strip_keys = {
        "machine_start_gcode", "machine_end_gcode", "change_filament_gcode",
        "layer_change_gcode", "before_layer_change_gcode", "machine_pause_gcode",
        "time_lapse_gcode", "template_custom_gcode",
        "scan_first_layer", "nozzle_type", "nozzle_hrc", "bed_exclude_area",
        "extruder_offset", "head_wrap_detect_zone", "ams_drying_temp"
    };
    for (const auto& k : strip_keys) cfg.erase(k);

    // Sanitize *_filament keys where Snapmaker Orca 2.4.3 enforces min = 1 (Bambu writes "0" meaning default/object)
    static const std::vector<std::string> min_one_filament_keys = {
        "solid_infill_filament", "sparse_infill_filament", "wall_filament"
    };
    for (const auto& k : min_one_filament_keys) {
        if (!cfg.contains(k)) continue;
        int val = 1;
        const auto& jv = cfg[k];
        if (jv.is_number_integer()) {
            val = jv.get<int>();
        } else if (jv.is_string()) {
            try { val = std::stoi(jv.get<std::string>()); } catch (...) { val = 1; }
        }
        if (val <= 0)
            cfg.erase(k);
    }

    // Remap support type
    if (cfg.contains("enable_support")) {
        const std::string sup = cfg["enable_support"].is_string()
            ? cfg["enable_support"].get<std::string>()
            : (cfg["enable_support"].is_boolean() && cfg["enable_support"].get<bool>() ? "1" : "0");
        if (sup == "1" || sup == "true") {
            std::string st = cfg.value("support_type", "");
            if (st.empty() || st == "tree") cfg["support_type"] = "tree(auto)";
        }
    }

    // Apply Snapmaker U1 2.4.3 system preset metadata
    // IMPORTANT: bbs_3mf.cpp expects "from": "project" to load embedded project settings!
    cfg["from"] = "project";
    cfg["snapvn_converted"] = "1";
    cfg["printer_model"] = "Snapmaker U1";
    cfg["printer_settings_id"] = report.target_printer_preset;
    cfg["print_settings_id"] = report.target_print_preset;
    cfg["printable_area"] = nlohmann::json::array({ "0x0", "270x0", "270x270", "0x270" });
    cfg["printable_height"] = "270";

    // Inject Creality/Orca anti-break multicolor prime tower defaults
    if (opts.inject_anti_break_tower) {
        cfg["wipe_tower_wall_type"] = "rib";
        cfg["prime_tower_enable_framework"] = "1";
        cfg["wipe_tower_fillet_wall"] = "1";
        cfg["prime_tower_brim_width"] = "12";
        cfg["prime_tower_brim_chamfer"] = "1";
        cfg["prime_tower_brim_chamfer_max_width"] = "8";
        cfg["wipe_tower_rib_width"] = "10";
        cfg["wipe_tower_extra_rib_length"] = "4";
        cfg["wipe_tower_cone_angle"] = "35";
        cfg["wipe_tower_max_purge_speed"] = "60";
    }

    // Preserve filament counts & pad to 4 toolheads
    if (cfg.contains("filament_colour") && cfg["filament_colour"].is_array())
        report.source_filaments = cfg["filament_colour"].size();
    if (opts.pad_4_toolheads)
        report.padded_filaments = pad_filaments_to_toolheads(cfg, 4);

    // Offline any2orca safety & compliance stages
    if (opts.remap_brim_and_nozzle) {
        strip_bambu_only_nozzle_variant_keys(cfg);
        report.remapped_brim = remap_brim_type(cfg);
    }
    if (opts.clamp_limits)
        report.clamped_limits = clamp_to_machine_limits(cfg);
    const size_t total_slots = (cfg.contains("filament_colour") && cfg["filament_colour"].is_array())
        ? cfg["filament_colour"].size() : 4;
    if (opts.pad_4_toolheads)
        set_filament_diameter_u1(cfg, total_slots);
    {
        nlohmann::json noz_arr = nlohmann::json::array();
        const size_t noz_count = std::max<size_t>(4, total_slots);
        for (size_t i = 0; i < noz_count; ++i)
            noz_arr.push_back(report.nozzle_label);
        cfg["nozzle_diameter"] = noz_arr;
    }
    map_filament_presets_to_u1(cfg, report.nozzle_label);

    // Populate different_settings_to_system so PresetBundle::load_config_model()
    // actually applies ALL converted print/process settings onto Snapmaker U1!
    {
        static const std::vector<std::string> tracked_print_keys = {
            "layer_height", "initial_layer_print_height", "wall_loops", "wall_generator",
            "top_shell_layers", "top_shell_thickness", "bottom_shell_layers", "bottom_shell_thickness",
            "top_surface_pattern", "bottom_surface_pattern", "sparse_infill_density", "sparse_infill_pattern",
            "internal_solid_infill_pattern", "detect_thin_wall", "detect_overhang_wall",
            "enable_support", "support_type", "support_style", "support_threshold_angle",
            "support_on_build_plate_only", "support_top_z_distance", "support_bottom_z_distance",
            "support_interface_top_layers", "support_interface_bottom_layers", "raft_layers",
            "brim_type", "brim_width", "brim_object_gap", "skirt_loops", "skirt_distance",
            "seam_position", "ironing_type", "ironing_flow", "ironing_speed", "ironing_spacing",
            "elefant_foot_compensation", "elefant_foot_compensation_layers",
            "xy_hole_compensation", "xy_contour_compensation", "slice_closing_radius", "resolution",
            "enable_arc_fitting", "precise_outer_wall", "precise_z_height", "reduce_infill_retraction",
            "reduce_crossing_wall", "infill_combination", "spiral_mode", "print_sequence",
            "fuzzy_skin", "fuzzy_skin_thickness", "fuzzy_skin_point_distance",
            "outer_wall_speed", "inner_wall_speed", "sparse_infill_speed", "internal_solid_infill_speed",
            "top_surface_speed", "gap_infill_speed", "bridge_speed", "support_speed", "support_interface_speed",
            "initial_layer_speed", "initial_layer_infill_speed", "travel_speed",
            "default_acceleration", "outer_wall_acceleration", "inner_wall_acceleration",
            "top_surface_acceleration", "initial_layer_acceleration", "travel_acceleration",
            "enable_prime_tower", "prime_tower_width", "prime_tower_brim_width", "prime_volume",
            "wipe_tower_wall_type", "prime_tower_enable_framework", "wipe_tower_fillet_wall",
            "prime_tower_brim_chamfer", "prime_tower_brim_chamfer_max_width",
            "wipe_tower_rib_width", "wipe_tower_extra_rib_length", "wipe_tower_cone_angle",
            "wipe_tower_max_purge_speed", "flush_into_infill", "flush_into_support",
            "line_width", "initial_layer_line_width", "outer_wall_line_width", "inner_wall_line_width",
            "sparse_infill_line_width", "internal_solid_infill_line_width", "top_surface_line_width",
            "support_line_width"
        };

        std::set<std::string> print_diff_set;
        std::vector<std::string> old_diffs;
        if (cfg.contains("different_settings_to_system") && cfg["different_settings_to_system"].is_array()) {
            for (const auto& el : cfg["different_settings_to_system"])
                old_diffs.push_back(el.is_string() ? el.get<std::string>() : "");
        }
        if (!old_diffs.empty() && !old_diffs[0].empty()) {
            std::stringstream ss(old_diffs[0]);
            std::string tok;
            while (std::getline(ss, tok, ';')) {
                if (!tok.empty()) print_diff_set.insert(tok);
            }
        }
        for (const auto& k : tracked_print_keys) {
            if (cfg.contains(k)) print_diff_set.insert(k);
        }

        std::string joined_print;
        for (const auto& k : print_diff_set) {
            if (!joined_print.empty()) joined_print += ";";
            joined_print += k;
        }

        nlohmann::json new_diffs = nlohmann::json::array();
        new_diffs.push_back(joined_print);
        for (size_t fi = 0; fi < total_slots; ++fi) {
            const size_t idx = fi + 1;
            new_diffs.push_back(idx < old_diffs.size() ? old_diffs[idx] : "");
        }
        new_diffs.push_back(""); // printer diff slot (use clean U1 machine defaults)
        cfg["different_settings_to_system"] = new_diffs;
    }

    report.converted = true;
}

inline bool convert_b2o_to_u1_3mf(const std::string& input_path, const std::string& output_path, B2OReport& report, const B2OOptions& opts = B2OOptions{}) {
    FILE* fin = boost::nowide::fopen(input_path.c_str(), "rb");
    if (!fin) {
        report.error = "Không mở được file .3mf nguồn.";
        return false;
    }
    mz_zip_archive zin{};
    if (!mz_zip_reader_init_cfile(&zin, fin, 0, 0)) {
        std::fclose(fin);
        report.error = "Không mở được file .3mf nguồn.";
        return false;
    }

    // Pass 1: Read & convert Metadata/project_settings.config first so we know shift_dx/shift_dy
    const int cfg_idx = mz_zip_reader_locate_file(&zin, "Metadata/project_settings.config", nullptr, 0);
    std::string converted_cfg_str;
    bool has_converted_cfg = false;

    if (cfg_idx >= 0) {
        size_t sz = 0;
        void* p = mz_zip_reader_extract_to_heap(&zin, static_cast<mz_uint>(cfg_idx), &sz, 0);
        if (p) {
            try {
                std::string raw(static_cast<const char*>(p), sz);
                auto cfg = nlohmann::json::parse(raw, nullptr, true, true);
                convert_project_settings_to_u1(cfg, report, opts);
                if (!report.already_u1) {
                    converted_cfg_str = cfg.dump(2);
                    has_converted_cfg = true;
                }
            } catch (const std::exception& e) {
                report.error = std::string("Lỗi đọc project_settings.config: ") + e.what();
            }
            mz_free(p);
        }
    }

    // Already Snapmaker U1 -> just copy through safely
    if (report.already_u1) {
        mz_zip_reader_end(&zin);
        std::fclose(fin);
        if (input_path != output_path) {
            boost::system::error_code ec;
            boost::filesystem::copy_file(
                boost::filesystem::path(boost::nowide::widen(input_path)),
                boost::filesystem::path(boost::nowide::widen(output_path)),
                boost::filesystem::copy_options::overwrite_existing, ec);
        }
        return true;
    }

    // Pass 2: Write converted archive via miniz writer (UTF-8 safe FILE*)
    FILE* fout = boost::nowide::fopen(output_path.c_str(), "wb");
    if (!fout) {
        mz_zip_reader_end(&zin);
        std::fclose(fin);
        report.error = "Không tạo được file .3mf đầu ra.";
        return false;
    }
    mz_zip_archive zout{};
    if (!mz_zip_writer_init_cfile(&zout, fout, 0)) {
        std::fclose(fout);
        mz_zip_reader_end(&zin);
        std::fclose(fin);
        report.error = "Không tạo được file .3mf đầu ra.";
        return false;
    }

    const mz_uint num_files = mz_zip_reader_get_num_files(&zin);
    for (mz_uint i = 0; i < num_files; ++i) {
        mz_zip_archive_file_stat st{};
        if (!mz_zip_reader_file_stat(&zin, i, &st)) continue;
        const std::string entry_name(st.m_filename);

        if (opts.drop_foreign_cache && should_drop_from_bambu(entry_name)) {
            report.dropped_files++;
            continue;
        }

        if (st.m_is_directory) {
            mz_zip_writer_add_mem(&zout, entry_name.c_str(), nullptr, 0, MZ_NO_COMPRESSION);
            continue;
        }

        if (entry_name == "Metadata/project_settings.config" && has_converted_cfg) {
            mz_zip_writer_add_mem(&zout, entry_name.c_str(),
                converted_cfg_str.data(), converted_cfg_str.size(), MZ_DEFAULT_COMPRESSION);
            continue;
        }

        if (opts.recenter_bed && (entry_name == "3D/3dmodel.model" || entry_name == "Metadata/model_settings.config")) {
            size_t sz = 0;
            void* p = mz_zip_reader_extract_to_heap(&zin, i, &sz, 0);
            if (p) {
                std::string xml(static_cast<const char*>(p), sz);
                mz_free(p);
                xml = (entry_name == "3D/3dmodel.model")
                    ? recenter_3dmodel_xml(xml, report.shift_dx, report.shift_dy)
                    : recenter_model_settings_xml(xml, report.shift_dx, report.shift_dy);
                mz_zip_writer_add_mem(&zout, entry_name.c_str(),
                    xml.data(), xml.size(), MZ_DEFAULT_COMPRESSION);
            }
            continue;
        }

        // Count preserved paint_color attributes inside 3D/Objects/*.model (copied byte-for-byte!)
        if (entry_name.size() > 6 && entry_name.substr(entry_name.size() - 6) == ".model") {
            size_t sz = 0;
            void* p = mz_zip_reader_extract_to_heap(&zin, i, &sz, 0);
            if (p) {
                const std::string_view sv(static_cast<const char*>(p), sz);
                size_t search_pos = 0;
                while ((search_pos = sv.find("paint_color=\"", search_pos)) != std::string_view::npos) {
                    report.preserved_paint_tags++;
                    search_pos += 13;
                }
                mz_zip_writer_add_mem(&zout, entry_name.c_str(), p, sz, MZ_DEFAULT_COMPRESSION);
                mz_free(p);
                continue;
            }
        }

        // Fast lossless clone for all other files (thumbnails, geometry, relations)
        mz_zip_writer_add_from_zip_reader(&zout, &zin, i);
    }

    const bool ok = mz_zip_writer_finalize_archive(&zout) && mz_zip_writer_end(&zout);
    std::fclose(fout);
    mz_zip_reader_end(&zin);
    std::fclose(fin);
    if (!ok) {
        report.error = "Lỗi hoàn tất nén .3mf đầu ra.";
        return false;
    }
    report.converted = true;
    return true;
}

} // namespace SnapVN
} // namespace Slic3r

#endif // slic3r_GUI_SnapVN_B2OConverter_hpp_
