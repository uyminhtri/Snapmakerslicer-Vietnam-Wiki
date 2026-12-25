#ifndef slic3r_GUI_SnapVN_ColorStore_hpp_
#define slic3r_GUI_SnapVN_ColorStore_hpp_

#include "libslic3r/Model.hpp"
#include "libslic3r/TriangleMesh.hpp"
#include "libslic3r/Point.hpp"
#include "libslic3r/SLA/Hollowing.hpp"
#include <boost/filesystem.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace Slic3r {
namespace SnapVN {

struct TriangleColorEntry {
    Vec3f       centroid;
    Vec3f       normal;
    std::string paint_str;
    std::string signature;
};

struct ColorSnapshot {
    std::vector<TriangleColorEntry>                  entries;
    std::unordered_map<std::string, std::string>     exact_map;
    std::unordered_map<std::string, std::vector<size_t>> spatial_grid;
    float                                            cell_size = 2.0f;
    bool                                             empty() const { return entries.empty(); }
};

struct ColorRestoreStats {
    size_t total_tris = 0;
    size_t exact_matches = 0;
    size_t projected_matches = 0;
    double preserved_percent = 100.0;
};

inline int64_t qcoord(float v) {
    return static_cast<int64_t>(std::llround(static_cast<double>(v) * 1000.0));
}

inline std::string make_tri_signature(const Vec3f& a, const Vec3f& b, const Vec3f& c) {
    auto fmt = [](const Vec3f& v) {
        return std::to_string(qcoord(v.x())) + "," + std::to_string(qcoord(v.y())) + "," + std::to_string(qcoord(v.z()));
    };
    std::array<std::string, 3> vs = { fmt(a), fmt(b), fmt(c) };
    std::sort(vs.begin(), vs.end());
    return vs[0] + "|" + vs[1] + "|" + vs[2];
}

inline std::string grid_key(int ix, int iy, int iz) {
    return std::to_string(ix) + "," + std::to_string(iy) + "," + std::to_string(iz);
}

inline ColorSnapshot snapshot_volume_colors(const ModelVolume& mv) {
    ColorSnapshot snap;
    if (mv.mmu_segmentation_facets.empty())
        return snap;

    const indexed_triangle_set& its = mv.mesh().its;
    const size_t tri_count = its.indices.size();
    if (tri_count == 0)
        return snap;

    const BoundingBoxf3 bb = mv.mesh().bounding_box();
    const Vec3d sz = bb.size();
    const double max_dim = std::max({ sz.x(), sz.y(), sz.z(), 1.0 });
    snap.cell_size = static_cast<float>(std::max(max_dim / 32.0, 0.5));

    snap.entries.reserve(tri_count);
    for (size_t t = 0; t < tri_count; ++t) {
        const std::string pstr = mv.mmu_segmentation_facets.get_triangle_as_string(static_cast<int>(t));
        if (pstr.empty())
            continue;

        const stl_triangle_vertex_indices& idx = its.indices[t];
        const Vec3f& a = its.vertices[idx[0]];
        const Vec3f& b = its.vertices[idx[1]];
        const Vec3f& c = its.vertices[idx[2]];

        const Vec3f centroid = (a + b + c) / 3.0f;
        Vec3f n = (b - a).cross(c - a);
        const float len = n.norm();
        if (len > 1e-6f) n /= len;

        const std::string sig = make_tri_signature(a, b, c);
        const size_t entry_idx = snap.entries.size();
        snap.entries.push_back({ centroid, n, pstr, sig });
        if (snap.exact_map.find(sig) == snap.exact_map.end())
            snap.exact_map.emplace(sig, pstr);

        const int ix = static_cast<int>(std::floor(centroid.x() / snap.cell_size));
        const int iy = static_cast<int>(std::floor(centroid.y() / snap.cell_size));
        const int iz = static_cast<int>(std::floor(centroid.z() / snap.cell_size));
        snap.spatial_grid[grid_key(ix, iy, iz)].push_back(entry_idx);
    }

    return snap;
}

inline ColorRestoreStats restore_volume_colors(ModelVolume& mv, const ColorSnapshot& snap) {
    ColorRestoreStats stats;
    if (snap.empty())
        return stats;

    const indexed_triangle_set& its = mv.mesh().its;
    const size_t tri_count = its.indices.size();
    stats.total_tris = tri_count;
    if (tri_count == 0)
        return stats;

    mv.mmu_segmentation_facets.reset();
    mv.mmu_segmentation_facets.reserve(static_cast<int>(tri_count));

    for (size_t t = 0; t < tri_count; ++t) {
        const stl_triangle_vertex_indices& idx = its.indices[t];
        const Vec3f& a = its.vertices[idx[0]];
        const Vec3f& b = its.vertices[idx[1]];
        const Vec3f& c = its.vertices[idx[2]];

        const std::string sig = make_tri_signature(a, b, c);
        auto it = snap.exact_map.find(sig);
        if (it != snap.exact_map.end()) {
            mv.mmu_segmentation_facets.set_triangle_from_string(static_cast<int>(t), it->second);
            stats.exact_matches++;
            continue;
        }

        const Vec3f centroid = (a + b + c) / 3.0f;
        Vec3f n = (b - a).cross(c - a);
        const float len = n.norm();
        if (len > 1e-6f) n /= len;

        const int gx = static_cast<int>(std::floor(centroid.x() / snap.cell_size));
        const int gy = static_cast<int>(std::floor(centroid.y() / snap.cell_size));
        const int gz = static_cast<int>(std::floor(centroid.z() / snap.cell_size));

        float best_score = std::numeric_limits<float>::max();
        const std::string* best_str = nullptr;

        for (int dx = -1; dx <= 1; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dz = -1; dz <= 1; ++dz) {
                    auto git = snap.spatial_grid.find(grid_key(gx + dx, gy + dy, gz + dz));
                    if (git == snap.spatial_grid.end()) continue;
                    for (size_t eidx : git->second) {
                        const TriangleColorEntry& e = snap.entries[eidx];
                        const float dot = e.normal.dot(n);
                        if (dot < 0.25f) continue;
                        const float dist_sq = (e.centroid - centroid).squaredNorm();
                        const float score = dist_sq / std::max(dot, 0.25f);
                        if (score < best_score) {
                            best_score = score;
                            best_str = &e.paint_str;
                        }
                    }
                }
            }
        }

        if (best_str != nullptr) {
            mv.mmu_segmentation_facets.set_triangle_from_string(static_cast<int>(t), *best_str);
            stats.projected_matches++;
        }
    }

    mv.mmu_segmentation_facets.shrink_to_fit();
    const size_t preserved = stats.exact_matches + stats.projected_matches;
    stats.preserved_percent = tri_count > 0 ? (100.0 * static_cast<double>(preserved) / static_cast<double>(tri_count)) : 100.0;
    return stats;
}

/**
 * Hollow (kiểu Creality Print) trực tiếp trên ModelVolume của Snapmaker Orca
 * bằng nhân OpenVDB SDF thật (Slic3r::sla::generate_interior):
 * - Không bị lệch góc chéo / xuyên thủng thành như offset theo smooth vertex normal.
 * - Bù scale World-Space theo mm thực tế.
 * - Vỏ ngoài (0 .. num_tris - 1) giữ nguyên 100.000% đỉnh, tam giác và mmu_segmentation_facets (paint_color).
 */
inline bool hollow_volume_preserve_color(ModelVolume& mv, double wall_thickness_mm, const Vec3d& instance_scale) {
    const indexed_triangle_set& src = mv.mesh().its;
    const size_t num_verts = src.vertices.size();
    const size_t num_tris = src.indices.size();
    if (num_verts == 0 || num_tris == 0 || wall_thickness_mm <= 0.1)
        return false;

    // 1) Snapshot exact outer shell paint_color strictly by triangle index (0..num_tris-1)
    std::vector<std::string> outer_paint;
    const bool has_paint = !mv.mmu_segmentation_facets.empty();
    if (has_paint) {
        outer_paint.resize(num_tris);
        for (size_t t = 0; t < num_tris; ++t) {
            outer_paint[t] = mv.mmu_segmentation_facets.get_triangle_as_string(static_cast<int>(t));
        }
    }

    // 2) Scale mesh into World Space so wall_thickness_mm is exact in real mm
    const double sx = std::max(std::abs(instance_scale.x()), 1e-4);
    const double sy = std::max(std::abs(instance_scale.y()), 1e-4);
    const double sz = std::max(std::abs(instance_scale.z()), 1e-4);

    indexed_triangle_set scaled_its = src;
    for (auto& v : scaled_its.vertices) {
        v.x() = static_cast<float>(v.x() * sx);
        v.y() = static_cast<float>(v.y() * sy);
        v.z() = static_cast<float>(v.z() * sz);
    }
    TriangleMesh scaled_mesh(std::move(scaled_its));

    // 3) Generate watertight, self-intersection-free inner cavity via native OpenVDB SDF
    //    Use adaptive quality to prevent hangs/OOM on large models and provide valid JobController callbacks
    //    (Hollowing.cpp invokes ctl.stopcondition() and ctl.statuscb() unconditionally).
    const double max_dim = scaled_mesh.bounding_box().size().maxCoeff();
    double adaptive_quality = 0.35;
    if (max_dim > 120.0) adaptive_quality = 0.15;
    else if (max_dim > 60.0) adaptive_quality = 0.25;

    Slic3r::sla::HollowingConfig cfg;
    cfg.min_thickness    = wall_thickness_mm;
    cfg.quality          = adaptive_quality;
    cfg.closing_distance = 0.5;
    cfg.enabled          = true;

    Slic3r::sla::JobController ctl;
    ctl.statuscb      = [](unsigned, const std::string&) {};
    ctl.stopcondition = []() { return false; };
    ctl.cancelfn      = []() {};

    Slic3r::sla::InteriorPtr interior;
    try {
        interior = Slic3r::sla::generate_interior(scaled_mesh, cfg, ctl);
    } catch (...) {
        return false;
    }
    if (!interior)
        return false;

    indexed_triangle_set inner_its = Slic3r::sla::get_mesh(*interior);
    if (inner_its.vertices.empty() || inner_its.indices.empty())
        return false;

    // 4) Scale inner cavity back to object local space
    for (auto& v : inner_its.vertices) {
        v.x() = static_cast<float>(v.x() / sx);
        v.y() = static_cast<float>(v.y() / sy);
        v.z() = static_cast<float>(v.z() / sz);
    }

    // 5) Merge outer shell (indices 0..num_tris-1 untouched!) + OpenVDB inner cavity (already inward-wound)
    indexed_triangle_set out;
    out.vertices.reserve(num_verts + inner_its.vertices.size());
    out.indices.reserve(num_tris + inner_its.indices.size());

    out.vertices.insert(out.vertices.end(), src.vertices.begin(), src.vertices.end());
    out.indices.insert(out.indices.end(), src.indices.begin(), src.indices.end());

    const int base_v = static_cast<int>(num_verts);
    out.vertices.insert(out.vertices.end(), inner_its.vertices.begin(), inner_its.vertices.end());
    for (const auto& tri : inner_its.indices) {
        out.indices.emplace_back(tri[0] + base_v, tri[1] + base_v, tri[2] + base_v);
    }

    mv.set_mesh(std::move(out));
    mv.calculate_convex_hull();

    // 6) Restore outer shell mmu_segmentation_facets ONLY (index-for-index, zero bleed to inner cavity)
    if (has_paint) {
        mv.mmu_segmentation_facets.reset();
        mv.mmu_segmentation_facets.reserve(static_cast<int>(num_tris));
        for (size_t t = 0; t < num_tris; ++t) {
            if (!outer_paint[t].empty()) {
                mv.mmu_segmentation_facets.set_triangle_from_string(static_cast<int>(t), outer_paint[t]);
            }
        }
        mv.mmu_segmentation_facets.shrink_to_fit();
    }

    return true;
}

struct AiMeshScanSummary {
    std::string printer_name;
    size_t total_tris = 0;
    size_t bad_edges = 0;
    double dx = 0.0, dy = 0.0, dz = 0.0;
    double overhang45 = 0.0;
    double overhang60 = 0.0;
    bool has_paint = false;
    int score = 100;
    double rec_layer_height = 0.2;
    int rec_wall_loops = 2;
    int rec_infill_percent = 15;
    bool rec_enable_support = false;
    double rec_brim_width = 0.0;
    // Anti-break Prime Tower recommendations (Creality Print / OrcaSlicer Cone+Rib)
    std::string rec_tower_wall_type = "rib";
    double rec_tower_brim_width = 12.0;
    double rec_tower_cone_angle = 35.0;
    double rec_tower_max_speed = 60.0;
    double rec_tower_rib_width = 10.0;
    double rec_tower_extra_rib_length = 6.0;
    bool rec_tower_enable_framework = true;
    std::string gemini_context_line;
};

inline AiMeshScanSummary scan_model_summary(const Model& model, const std::string& printer_name) {
    AiMeshScanSummary s;
    s.printer_name = printer_name;
    double overhang45_area = 0.0;
    double overhang60_area = 0.0;
    double total_area = 0.0;
    double min_x = 1e9, min_y = 1e9, min_z = 1e9;
    double max_x = -1e9, max_y = -1e9, max_z = -1e9;

    for (const ModelObject* mo : model.objects) {
        for (const ModelVolume* mv : mo->volumes) {
            if (!mv->is_model_part()) continue;
            if (!mv->mmu_segmentation_facets.empty()) s.has_paint = true;
            const indexed_triangle_set& its = mv->mesh().its;
            s.total_tris += its.indices.size();
            for (const auto& tri : its.indices) {
                const Vec3f& a = its.vertices[tri[0]];
                const Vec3f& b = its.vertices[tri[1]];
                const Vec3f& c = its.vertices[tri[2]];
                for (const Vec3f* v : { &a, &b, &c }) {
                    min_x = std::min(min_x, double(v->x()));
                    min_y = std::min(min_y, double(v->y()));
                    min_z = std::min(min_z, double(v->z()));
                    max_x = std::max(max_x, double(v->x()));
                    max_y = std::max(max_y, double(v->y()));
                    max_z = std::max(max_z, double(v->z()));
                }
                Vec3f n = (b - a).cross(c - a);
                const double area = 0.5 * n.norm();
                if (area <= 1e-6) continue;
                n.normalize();
                total_area += area;
                if (n.z() < -0.707f) {
                    overhang45_area += area;
                    if (n.z() < -0.866f) overhang60_area += area;
                }
            }
        }
        s.bad_edges += static_cast<size_t>(mo->get_repaired_errors_count());
    }

    if (s.total_tris > 0) {
        s.dx = max_x - min_x;
        s.dy = max_y - min_y;
        s.dz = max_z - min_z;
    }
    s.overhang45 = total_area > 0 ? (overhang45_area / total_area) * 100.0 : 0.0;
    s.overhang60 = total_area > 0 ? (overhang60_area / total_area) * 100.0 : 0.0;

    if (s.bad_edges > 0) s.score -= std::min(25, static_cast<int>(s.bad_edges / 10 + 5));
    if (s.overhang60 > 4.0) s.score -= 15;
    else if (s.overhang45 > 8.0) s.score -= 8;
    const double min_fp = std::max(std::min(s.dx, s.dy), 1.0);
    const double stability = s.dz / min_fp;
    if (stability > 2.5) {
        s.score -= 10;
        s.rec_brim_width = 8.0;
    }
    if (s.score < 20) s.score = 20;

    s.rec_layer_height = (s.dz > 0.0 && s.dz < 50.0) ? 0.16 : 0.20;
    s.rec_enable_support = (s.overhang45 > 6.0 || s.overhang60 > 2.5);

    // Height-adaptive Anti-Break Prime Tower strategy (Creality Print / OrcaSlicer best practices)
    if (s.dz >= 180.0) {
        s.rec_tower_wall_type = "cone";
        s.rec_tower_cone_angle = 45.0;
        s.rec_tower_brim_width = 25.0;
        s.rec_tower_max_speed = 45.0;
        s.rec_tower_rib_width = 12.0;
        s.rec_tower_extra_rib_length = 8.0;
    } else if (s.dz >= 120.0) {
        s.rec_tower_wall_type = "cone";
        s.rec_tower_cone_angle = 35.0;
        s.rec_tower_brim_width = 18.0;
        s.rec_tower_max_speed = 50.0;
        s.rec_tower_rib_width = 10.0;
        s.rec_tower_extra_rib_length = 6.0;
    } else if (s.dz >= 60.0) {
        s.rec_tower_wall_type = "rib";
        s.rec_tower_cone_angle = 35.0;
        s.rec_tower_brim_width = 12.0;
        s.rec_tower_max_speed = 60.0;
        s.rec_tower_rib_width = 10.0;
        s.rec_tower_extra_rib_length = 4.0;
    } else {
        s.rec_tower_wall_type = "rib";
        s.rec_tower_cone_angle = 30.0;
        s.rec_tower_brim_width = 8.0;
        s.rec_tower_max_speed = 75.0;
        s.rec_tower_rib_width = 8.0;
        s.rec_tower_extra_rib_length = 2.0;
    }
    s.rec_tower_enable_framework = true;

    std::ostringstream ctx;
    ctx.precision(1);
    ctx << std::fixed
        << "[Snapmakerslicer-Vietnam · Máy: " << s.printer_name << "] "
        << s.dx << "x" << s.dy << "x" << s.dz << "mm · "
        << s.total_tris << " tris · badEdges=" << s.bad_edges
        << " · overhang45=" << s.overhang45 << "% · overhang60=" << s.overhang60 << "%";
    s.gemini_context_line = ctx.str();
    return s;
}

inline std::string format_ai_mesh_report_vi(const AiMeshScanSummary& s) {
    std::ostringstream oss;
    oss.precision(1);
    oss << std::fixed;
    oss << "=== KẾT QUẢ QUÉT LƯỚI & LỜI KHUYÊN AI ===\n"
        << "Điểm sẵn sàng in: " << s.score << " / 100\n"
        << "Máy in: " << s.printer_name << "\n"
        << "Kích thước bao: " << s.dx << " x " << s.dy << " x " << s.dz << " mm\n"
        << "Số tam giác: " << s.total_tris << " | Lỗi cạnh hở (badEdges): " << s.bad_edges << "\n"
        << "Vùng treo (Overhang): >45° = " << s.overhang45 << "% | >60° = " << s.overhang60 << "%\n"
        << "Có tô màu đa sắc (paint_color): " << (s.has_paint ? "CÓ (đã bảo vệ khi Hollow / Fix)" : "Không") << "\n\n"
        << "--- CÀI ĐẶT GỢI Ý (1 chạm) ---\n"
        << "• Layer Height: " << s.rec_layer_height << " mm\n"
        << "• Wall Loops: " << s.rec_wall_loops << " | Infill: " << s.rec_infill_percent << "% (gyroid)\n"
        << "• Support: " << (s.rec_enable_support ? "BẬT Tree Support (auto)" : "Tắt") << "\n"
        << "• Outer Brim: " << s.rec_brim_width << " mm\n\n"
        << "--- CHỐNG GÃY THÁP ĐA SẮC (Creality / Cone+Rib) ---\n"
        << "• Wall type: " << (s.rec_tower_wall_type == "cone" ? "Cone (loe đáy ổn định)" : "Rib (4 gân tăng cứng)") << "\n"
        << "• Internal ribs (khung xương trong): BẬT\n"
        << "• Tower Brim: " << s.rec_tower_brim_width << " mm | Cone angle: " << s.rec_tower_cone_angle << "°\n"
        << "• Rib width: " << s.rec_tower_rib_width << " mm | Extra rib length: " << s.rec_tower_extra_rib_length << " mm\n"
        << "• Max purge speed: " << s.rec_tower_max_speed << " mm/s\n"
        << "• Mẹo thêm cho mẫu rất cao: Tăng Z-hop lên 0.6–0.8mm & lau sạch bàn PEI.\n\n"
        << "Context AI: " << s.gemini_context_line;
    return oss.str();
}

inline std::string answer_vietnamese_ai_question(const std::string& question, const AiMeshScanSummary& s) {
    std::string q = question;
    std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::ostringstream oss;
    oss.precision(1);
    oss << std::fixed;

    if (q.find("support") != std::string::npos || q.find("treo") != std::string::npos) {
        oss << "Phân tích Support cho " << s.printer_name << ":\n"
            << "• Overhang >45°: " << s.overhang45 << "% | >60°: " << s.overhang60 << "%\n"
            << (s.rec_enable_support
                    ? "• Khuyến nghị: BẬT Tree Support (auto). Với PETG hãy tăng Top Z-distance lên 0.24mm để dễ tháo."
                    : "• Khuyến nghị: Có thể TẮT Support để tiết kiệm nhựa và thời gian.");
    } else if (q.find("hollow") != std::string::npos || q.find("rỗng") != std::string::npos || q.find("nóc") != std::string::npos) {
        oss << "Tư vấn Hollow (giữ màu 100%):\n"
            << "• Nên dùng độ dày thành 2.0 – 2.5 mm (World-Space mm) để tránh sập nóc và đảm bảo 4-5 lớp tường với vòi 0.4mm.\n"
            << "• Nút \"Hollow (Giữ màu 100%)\" sẽ giữ nguyên toàn bộ paint_color vỏ ngoài.";
    } else if (q.find("tháp") != std::string::npos || q.find("tower") != std::string::npos || q.find("gãy") != std::string::npos || q.find("lật") != std::string::npos) {
        oss << "Khắc phục triệt để tháp đa sắc dễ gãy khi lên cao (" << s.dz << " mm):\n"
            << "1. Đổi Wall type → " << (s.rec_tower_wall_type == "cone" ? "Cone (góc " : "Rib (4 gân)")
            << (s.rec_tower_wall_type == "cone" ? (std::to_string(static_cast<int>(s.rec_tower_cone_angle)) + "°)") : "") << "\n"
            << "2. BẬT Internal ribs (khung xương chéo bên trong tháp) + Fillet wall.\n"
            << "3. Tăng Prime tower brim width → " << s.rec_tower_brim_width << " mm (có chamfer).\n"
            << "4. Hạ Max purge speed trên tháp → " << s.rec_tower_max_speed << " mm/s để tránh rung lắc.\n"
            << "5. Tăng Z-hop khi travel lên 0.6–0.8mm tránh đầu in quẹt gãy tháp.\n"
            << "→ Bấm nút \"Chống gãy tháp đa sắc (Cone+Rib)\" để áp dụng tự động 1 chạm!";
    } else if (q.find("màu") != std::string::npos || q.find("u1") != std::string::npos || q.find("color") != std::string::npos) {
        oss << "Gợi ý chia màu trên Snapmaker U1 (4 đầu in T0-T3):\n"
            << "• Đặt màu nền / khối lớn nhất vào Nozzle 1 (T0) để giảm số lần đổi toolhead.\n"
            << "• Khi bấm Fix Model hoặc Hollow, màu đã tô (mmu_segmentation_facets) được bảo toàn.";
    } else {
        oss << format_ai_mesh_report_vi(s);
    }
    return oss.str();
}

inline bool repair_volume_preserve_color(ModelVolume& mv) {
    if (!mv.is_model_part())
        return false;
    try {
        const ColorSnapshot snap = snapshot_volume_colors(mv);
        TriangleMesh src(mv.mesh());
        if (src.empty())
            return false;
        const std::string tmp_stl = (boost::filesystem::temp_directory_path() /
            ("snapvn_repair_" + std::to_string(std::time(nullptr)) + "_" + std::to_string(reinterpret_cast<uintptr_t>(&mv)) + ".stl")).string();
        if (!src.write_binary(tmp_stl.c_str()))
            return false;
        TriangleMesh repaired;
        const bool ok = repaired.ReadSTLFile(tmp_stl.c_str(), true);
        std::remove(tmp_stl.c_str());
        if (!ok || repaired.empty())
            return false;
        mv.set_mesh(std::move(repaired));
        if (!snap.empty())
            restore_volume_colors(mv, snap);
        return true;
    } catch (...) {
        return false;
    }
}

inline std::string build_ai_mesh_report_json(const Model& model, const std::string& printer_name) {
    const AiMeshScanSummary s = scan_model_summary(model, printer_name);
    std::ostringstream oss;
    oss << "{"
        << "\"printer\":\"" << s.printer_name << "\","
        << "\"tris\":" << s.total_tris << ","
        << "\"dx\":" << s.dx << ",\"dy\":" << s.dy << ",\"dz\":" << s.dz << ","
        << "\"badEdges\":" << s.bad_edges << ","
        << "\"overhang45\":" << s.overhang45 << ","
        << "\"overhang60\":" << s.overhang60 << ","
        << "\"hasPaint\":" << (s.has_paint ? "true" : "false") << ","
        << "\"score\":" << s.score
        << "}";
    return oss.str();
}

} // namespace SnapVN
} // namespace Slic3r

#endif // slic3r_GUI_SnapVN_ColorStore_hpp_
