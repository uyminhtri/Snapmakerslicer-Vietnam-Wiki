#ifndef slic3r_GUI_SnapVN_ColorStore_hpp_
#define slic3r_GUI_SnapVN_ColorStore_hpp_

#include "libslic3r/Model.hpp"
#include "libslic3r/TriangleMesh.hpp"
#include "libslic3r/TriangleSelector.hpp"
#include "libslic3r/Point.hpp"
#include "libslic3r/SLA/Hollowing.hpp"
#include <boost/filesystem.hpp>
#include <boost/nowide/convert.hpp>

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

struct PaintedSubTri {
    Vec3f         a, b, c;
    Vec3f         normal;
    BoundingBoxf3 bb;
    int           color_idx = 0;
};

struct ColorSnapshot {
    std::vector<TriangleColorEntry>                  entries;
    std::unordered_map<std::string, std::string>     exact_map;
    std::unordered_map<std::string, std::vector<size_t>> spatial_grid;
    float                                            cell_size = 2.0f;
    Vec3f                                            bb_center = Vec3f::Zero();
    // Geometric sub-triangle color index (for cut triangles that span multiple painted bands)
    std::vector<PaintedSubTri>                       sub_tris;
    std::unordered_map<std::string, std::vector<size_t>> sub_tri_grid;
    float                                            sub_cell_size = 2.0f;
    std::vector<int>                                 used_colors;
    bool                                             empty() const { return entries.empty() && sub_tris.empty(); }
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
    // Keep exact vertex order (V0, V1, V2) so exact_map never applies a subdivided
    // TriangleSelector bitstream to cyclically permuted vertices.
    return fmt(a) + "|" + fmt(b) + "|" + fmt(c);
}

inline std::string grid_key(int ix, int iy, int iz) {
    return std::to_string(ix) + "," + std::to_string(iy) + "," + std::to_string(iz);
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

    // 2) Scale mesh into World Space (instance scale * volume scale) so wall_thickness_mm is exact in real mm
    const Vec3d vol_scale = mv.get_scaling_factor();
    const double sx = std::max(std::abs(instance_scale.x() * vol_scale.x()), 1e-4);
    const double sy = std::max(std::abs(instance_scale.y() * vol_scale.y()), 1e-4);
    const double sz = std::max(std::abs(instance_scale.z() * vol_scale.z()), 1e-4);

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

    // Ensure inner cavity triangles are INWARD-wound (negative signed volume) so slicer never flips shell
    if (its_volume(inner_its) > 0.0f) {
        its_flip_triangles(inner_its);
    }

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
        mv.mmu_segmentation_facets.touch();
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

inline float point_to_triangle_dist_sq(const Vec3f& p, const Vec3f& a, const Vec3f& b, const Vec3f& c) {
    const Vec3f ab = b - a;
    const Vec3f ac = c - a;
    const Vec3f ap = p - a;
    const float d1 = ab.dot(ap);
    const float d2 = ac.dot(ap);
    if (d1 <= 0.f && d2 <= 0.f) return ap.squaredNorm();

    const Vec3f bp = p - b;
    const float d3 = ab.dot(bp);
    const float d4 = ac.dot(bp);
    if (d3 >= 0.f && d4 <= d3) return bp.squaredNorm();

    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.f && d1 >= 0.f && d3 <= 0.f) {
        const float v = d1 / (d1 - d3);
        return (a + v * ab - p).squaredNorm();
    }

    const Vec3f cp = p - c;
    const float d5 = ab.dot(cp);
    const float d6 = ac.dot(cp);
    if (d6 >= 0.f && d5 <= d6) return cp.squaredNorm();

    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.f && d2 >= 0.f && d6 <= 0.f) {
        const float w = d2 / (d2 - d6);
        return (a + w * ac - p).squaredNorm();
    }

    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.f && (d4 - d3) >= 0.f && (d5 - d6) >= 0.f) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return (b + w * (c - b) - p).squaredNorm();
    }

    const float denom = 1.f / (va + vb + vc);
    const float v = vb * denom;
    const float w = vc * denom;
    return (a + ab * v + ac * w - p).squaredNorm();
}

inline int query_subtri_color(const ColorSnapshot& snap, const Vec3f& pt, const Vec3f& normal, float max_dist_sq) {
    if (snap.sub_tris.empty())
        return 0;
    const float cs = snap.sub_cell_size;
    const int gx = static_cast<int>(std::floor(pt.x() / cs));
    const int gy = static_cast<int>(std::floor(pt.y() / cs));
    const int gz = static_cast<int>(std::floor(pt.z() / cs));

    float best_d2 = max_dist_sq;
    int best_color = 0;

    auto probe_cell = [&](int ix, int iy, int iz) {
        auto git = snap.sub_tri_grid.find(grid_key(ix, iy, iz));
        if (git == snap.sub_tri_grid.end()) return;
        for (size_t eidx : git->second) {
            const PaintedSubTri& e = snap.sub_tris[eidx];
            if (e.normal.dot(normal) < 0.5f) continue;
            const float d2 = point_to_triangle_dist_sq(pt, e.a, e.b, e.c);
            if (d2 < best_d2) {
                best_d2 = d2;
                best_color = e.color_idx;
            }
        }
    };

    probe_cell(gx, gy, gz);
    if (best_color == 0) {
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dz = -1; dz <= 1; ++dz)
                    if (dx != 0 || dy != 0 || dz != 0)
                        probe_cell(gx + dx, gy + dy, gz + dz);
    }
    return best_color;
}

inline bool subtri_aabb_overlaps_color(const ColorSnapshot& snap, const BoundingBoxf3& bb, const Vec3f& normal, int color_idx) {
    if (snap.sub_tris.empty())
        return false;
    const float pad = 0.25f;
    const float cs = snap.sub_cell_size;
    const int min_ix = static_cast<int>(std::floor((bb.min.x() - pad) / cs));
    const int min_iy = static_cast<int>(std::floor((bb.min.y() - pad) / cs));
    const int min_iz = static_cast<int>(std::floor((bb.min.z() - pad) / cs));
    const int max_ix = static_cast<int>(std::floor((bb.max.x() + pad) / cs));
    const int max_iy = static_cast<int>(std::floor((bb.max.y() + pad) / cs));
    const int max_iz = static_cast<int>(std::floor((bb.max.z() + pad) / cs));

    BoundingBoxf3 qbb = bb;
    qbb.min.array() -= pad;
    qbb.max.array() += pad;

    const int x1 = std::min(max_ix, min_ix + 16);
    const int y1 = std::min(max_iy, min_iy + 16);
    const int z1 = std::min(max_iz, min_iz + 16);

    for (int ix = min_ix; ix <= x1; ++ix) {
        for (int iy = min_iy; iy <= y1; ++iy) {
            for (int iz = min_iz; iz <= z1; ++iz) {
                auto git = snap.sub_tri_grid.find(grid_key(ix, iy, iz));
                if (git == snap.sub_tri_grid.end()) continue;
                for (size_t eidx : git->second) {
                    const PaintedSubTri& e = snap.sub_tris[eidx];
                    if (e.color_idx != color_idx) continue;
                    if (e.normal.dot(normal) < 0.5f) continue;
                    if (e.bb.intersects(qbb)) return true;
                }
            }
        }
    }
    return false;
}

class SnapVNTriangleSelector : public TriangleSelector {
public:
    explicit SnapVNTriangleSelector(const TriangleMesh& mesh, float edge_limit = 0.35f)
        : TriangleSelector(mesh, edge_limit) {}

    class CutColorCursor : public TriangleSelector::Cursor {
    public:
        CutColorCursor(const ColorSnapshot& snap,
                       const Transform3d& nv_tm,
                       const Vec3f& facet_normal,
                       int target_facet_idx,
                       int target_color,
                       float tol_sq)
            : TriangleSelector::Cursor(Vec3f::Zero(), 10.0f,
                                       Transform3d(Eigen::Scaling(0.125, 0.125, 0.125)),
                                       TriangleSelector::ClippingPlane()),
              m_snap(snap),
              m_nv_tm(nv_tm),
              m_facet_normal(facet_normal),
              m_target_facet_idx(target_facet_idx),
              m_target_color(target_color),
              m_tol_sq(tol_sq) {}

        bool is_mesh_point_inside(const Vec3f& point) const override {
            const Vec3f pt = (m_nv_tm * point.cast<double>()).cast<float>();
            return query_subtri_color(m_snap, pt, m_facet_normal, m_tol_sq) == m_target_color;
        }

        bool is_pointer_in_triangle(const Vec3f& p1, const Vec3f& p2, const Vec3f& p3) const override {
            const Vec3d w1 = m_nv_tm * p1.cast<double>();
            const Vec3d w2 = m_nv_tm * p2.cast<double>();
            const Vec3d w3 = m_nv_tm * p3.cast<double>();
            BoundingBoxf3 bb;
            bb.merge(w1);
            bb.merge(w2);
            bb.merge(w3);
            return subtri_aabb_overlaps_color(m_snap, bb, m_facet_normal, m_target_color);
        }

        bool is_edge_inside_cursor(const Triangle& tr, const std::vector<Vertex>& vertices) const override {
            const Vec3f& v0 = vertices[tr.verts_idxs[0]].v;
            const Vec3f& v1 = vertices[tr.verts_idxs[1]].v;
            const Vec3f& v2 = vertices[tr.verts_idxs[2]].v;
            const std::array<std::pair<const Vec3f*, const Vec3f*>, 3> edges = {
                std::make_pair(&v0, &v1),
                std::make_pair(&v1, &v2),
                std::make_pair(&v2, &v0)
            };
            static constexpr float ts[3] = { 0.25f, 0.5f, 0.75f };
            for (const auto& ed : edges) {
                for (float u : ts) {
                    const Vec3f sample = (*ed.first) * (1.f - u) + (*ed.second) * u;
                    if (is_mesh_point_inside(sample))
                        return true;
                }
            }
            return false;
        }

        bool is_facet_visible(int facet_idx, const std::vector<Vec3f>&) const override {
            return facet_idx == m_target_facet_idx;
        }

    private:
        const ColorSnapshot& m_snap;
        Transform3d          m_nv_tm;
        Vec3f                m_facet_normal;
        int                  m_target_facet_idx;
        int                  m_target_color;
        float                m_tol_sq;
    };

    void paint_facet_color(int facet_idx,
                           const ColorSnapshot& snap,
                           const Transform3d& nv_tm,
                           const Vec3f& facet_normal,
                           int color_idx,
                           float tol_sq) {
        this->select_patch(
            facet_idx,
            std::make_unique<CutColorCursor>(snap, nv_tm, facet_normal, facet_idx, color_idx, tol_sq),
            static_cast<EnforcerBlockerType>(color_idx),
            Transform3d::Identity(),
            true,
            0.f);
    }
};

inline ColorSnapshot snapshot_object_colors_world(const ModelObject& mo, const Transform3d& instance_matrix = Transform3d::Identity()) {
    ColorSnapshot snap;
    double max_dim = 1.0;
    for (const ModelVolume* mv : mo.volumes) {
        if (!mv || !mv->is_model_part() || mv->mmu_segmentation_facets.empty())
            continue;
        const Vec3d sz = mv->mesh().transformed_bounding_box(instance_matrix * mv->get_matrix()).size();
        max_dim = std::max({ max_dim, sz.x(), sz.y(), sz.z() });
    }
    snap.cell_size = static_cast<float>(std::max(max_dim / 32.0, 0.5));
    snap.sub_cell_size = static_cast<float>(std::max(max_dim / 16.0, 1.0));

    std::vector<int> color_seen;
    for (const ModelVolume* mv : mo.volumes) {
        if (!mv || !mv->is_model_part() || mv->mmu_segmentation_facets.empty())
            continue;
        const indexed_triangle_set& its = mv->mesh().its;
        const Transform3d tm = instance_matrix * mv->get_matrix();
        const bool flip_winding = tm.linear().determinant() < 0.0;
        const size_t tri_count = its.indices.size();
        for (size_t t = 0; t < tri_count; ++t) {
            const std::string pstr = mv->mmu_segmentation_facets.get_triangle_as_string(static_cast<int>(t));
            if (pstr.empty())
                continue;
            const stl_triangle_vertex_indices& idx = its.indices[t];
            const Vec3f a = (tm * its.vertices[idx[0]].cast<double>()).cast<float>();
            const Vec3f b = (tm * its.vertices[idx[1]].cast<double>()).cast<float>();
            const Vec3f c = (tm * its.vertices[idx[2]].cast<double>()).cast<float>();
            const Vec3f centroid = (a + b + c) / 3.0f;
            Vec3f n = flip_winding ? (c - a).cross(b - a) : (b - a).cross(c - a);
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

        // Extract exact geometric sub-triangles per painted color via FacetsAnnotation::get_facets()
        std::vector<indexed_triangle_set> its_per_color;
        mv->mmu_segmentation_facets.get_facets(*mv, its_per_color);
        for (size_t cidx = 1; cidx < its_per_color.size(); ++cidx) {
            const indexed_triangle_set& cits = its_per_color[cidx];
            if (cits.indices.empty())
                continue;
            color_seen.push_back(static_cast<int>(cidx));
            for (const stl_triangle_vertex_indices& idx : cits.indices) {
                const Vec3f a = (tm * cits.vertices[idx[0]].cast<double>()).cast<float>();
                const Vec3f b = (tm * cits.vertices[idx[1]].cast<double>()).cast<float>();
                const Vec3f c = (tm * cits.vertices[idx[2]].cast<double>()).cast<float>();
                Vec3f n = flip_winding ? (c - a).cross(b - a) : (b - a).cross(c - a);
                const float len = n.norm();
                if (len <= 1e-7f) continue;
                n /= len;
                BoundingBoxf3 bb;
                bb.merge(a.cast<double>());
                bb.merge(b.cast<double>());
                bb.merge(c.cast<double>());

                const size_t sidx = snap.sub_tris.size();
                snap.sub_tris.push_back({ a, b, c, n, bb, static_cast<int>(cidx) });

                const int min_ix = static_cast<int>(std::floor(bb.min.x() / snap.sub_cell_size));
                const int min_iy = static_cast<int>(std::floor(bb.min.y() / snap.sub_cell_size));
                const int min_iz = static_cast<int>(std::floor(bb.min.z() / snap.sub_cell_size));
                const int max_ix = std::min(static_cast<int>(std::floor(bb.max.x() / snap.sub_cell_size)), min_ix + 16);
                const int max_iy = std::min(static_cast<int>(std::floor(bb.max.y() / snap.sub_cell_size)), min_iy + 16);
                const int max_iz = std::min(static_cast<int>(std::floor(bb.max.z() / snap.sub_cell_size)), min_iz + 16);
                for (int ix = min_ix; ix <= max_ix; ++ix)
                    for (int iy = min_iy; iy <= max_iy; ++iy)
                        for (int iz = min_iz; iz <= max_iz; ++iz)
                            snap.sub_tri_grid[grid_key(ix, iy, iz)].push_back(sidx);
            }
        }
    }

    std::sort(color_seen.begin(), color_seen.end());
    color_seen.erase(std::unique(color_seen.begin(), color_seen.end()), color_seen.end());
    snap.used_colors = std::move(color_seen);
    return snap;
}

inline ColorRestoreStats restore_cut_volume_colors(ModelVolume& mv, const ColorSnapshot& snap, double max_dist_mm = 0.25) {
    ColorRestoreStats stats;
    if (snap.empty() || !mv.is_model_part())
        return stats;

    const indexed_triangle_set& its = mv.mesh().its;
    const size_t tri_count = its.indices.size();
    stats.total_tris = tri_count;
    if (tri_count == 0)
        return stats;

    const Transform3d tm = mv.get_matrix();
    const bool flip_winding = tm.linear().determinant() < 0.0;
    const float tol_sq = static_cast<float>(max_dist_mm * max_dist_mm);

    mv.mmu_segmentation_facets.reset();
    mv.mmu_segmentation_facets.reserve(static_cast<int>(tri_count));

    // Pass 1: exact O(1) copy for all uncut triangles
    std::vector<int> unmatched_facets;
    unmatched_facets.reserve(tri_count / 2 + 16);
    for (size_t t = 0; t < tri_count; ++t) {
        const stl_triangle_vertex_indices& idx = its.indices[t];
        const Vec3f a = (tm * its.vertices[idx[0]].cast<double>()).cast<float>();
        const Vec3f b = (tm * its.vertices[idx[1]].cast<double>()).cast<float>();
        const Vec3f c = (tm * its.vertices[idx[2]].cast<double>()).cast<float>();

        const std::string sig = make_tri_signature(a, b, c);
        auto it = snap.exact_map.find(sig);
        if (it != snap.exact_map.end()) {
            mv.mmu_segmentation_facets.set_triangle_from_string(static_cast<int>(t), it->second);
            stats.exact_matches++;
        } else {
            unmatched_facets.push_back(static_cast<int>(t));
        }
    }

    // Pass 2: subdivide cut triangles via TriangleSelector using exact geometric painted sub-triangles
    if (!unmatched_facets.empty() && !snap.sub_tris.empty() && !snap.used_colors.empty()) {
        SnapVNTriangleSelector selector(mv.mesh(), 0.35f);
        if (stats.exact_matches > 0)
            selector.deserialize(mv.mmu_segmentation_facets.get_data(), false);

        for (int t : unmatched_facets) {
            const stl_triangle_vertex_indices& idx = its.indices[t];
            const Vec3f a = (tm * its.vertices[idx[0]].cast<double>()).cast<float>();
            const Vec3f b = (tm * its.vertices[idx[1]].cast<double>()).cast<float>();
            const Vec3f c = (tm * its.vertices[idx[2]].cast<double>()).cast<float>();
            Vec3f n = flip_winding ? (c - a).cross(b - a) : (b - a).cross(c - a);
            const float len = n.norm();
            if (len <= 1e-7f) continue;
            n /= len;

            BoundingBoxf3 bb;
            bb.merge(a.cast<double>());
            bb.merge(b.cast<double>());
            bb.merge(c.cast<double>());

            bool painted_any = false;
            for (int color_idx : snap.used_colors) {
                if (!subtri_aabb_overlaps_color(snap, bb, n, color_idx))
                    continue;
                selector.paint_facet_color(t, snap, tm, n, color_idx, tol_sq);
                painted_any = true;
            }
            if (painted_any)
                stats.projected_matches++;
        }

        mv.mmu_segmentation_facets.set(selector);
    }

    mv.mmu_segmentation_facets.shrink_to_fit();
    mv.mmu_segmentation_facets.touch();
    const size_t preserved = stats.exact_matches + stats.projected_matches;
    stats.preserved_percent = tri_count > 0 ? (100.0 * static_cast<double>(preserved) / static_cast<double>(tri_count)) : 100.0;
    return stats;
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
    snap.bb_center = bb.center().cast<float>();
    const Vec3d sz = bb.size();
    const double max_dim = std::max({ sz.x(), sz.y(), sz.z(), 1.0 });
    snap.cell_size = static_cast<float>(std::max(max_dim / 32.0, 0.5));
    snap.sub_cell_size = static_cast<float>(std::max(max_dim / 16.0, 1.0));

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

    // Build exact geometric sub-triangle index per painted color (volume-local space)
    std::vector<int> color_seen;
    std::vector<indexed_triangle_set> its_per_color;
    mv.mmu_segmentation_facets.get_facets(mv, its_per_color);
    for (size_t cidx = 1; cidx < its_per_color.size(); ++cidx) {
        const indexed_triangle_set& cits = its_per_color[cidx];
        if (cits.indices.empty())
            continue;
        color_seen.push_back(static_cast<int>(cidx));
        for (const stl_triangle_vertex_indices& idx : cits.indices) {
            const Vec3f& a = cits.vertices[idx[0]];
            const Vec3f& b = cits.vertices[idx[1]];
            const Vec3f& c = cits.vertices[idx[2]];
            Vec3f n = (b - a).cross(c - a);
            const float len = n.norm();
            if (len <= 1e-7f) continue;
            n /= len;
            BoundingBoxf3 sbb;
            sbb.merge(a.cast<double>());
            sbb.merge(b.cast<double>());
            sbb.merge(c.cast<double>());

            const size_t sidx = snap.sub_tris.size();
            snap.sub_tris.push_back({ a, b, c, n, sbb, static_cast<int>(cidx) });

            const int min_ix = static_cast<int>(std::floor(sbb.min.x() / snap.sub_cell_size));
            const int min_iy = static_cast<int>(std::floor(sbb.min.y() / snap.sub_cell_size));
            const int min_iz = static_cast<int>(std::floor(sbb.min.z() / snap.sub_cell_size));
            const int max_ix = std::min(static_cast<int>(std::floor(sbb.max.x() / snap.sub_cell_size)), min_ix + 16);
            const int max_iy = std::min(static_cast<int>(std::floor(sbb.max.y() / snap.sub_cell_size)), min_iy + 16);
            const int max_iz = std::min(static_cast<int>(std::floor(sbb.max.z() / snap.sub_cell_size)), min_iz + 16);
            for (int ix = min_ix; ix <= max_ix; ++ix)
                for (int iy = min_iy; iy <= max_iy; ++iy)
                    for (int iz = min_iz; iz <= max_iz; ++iz)
                        snap.sub_tri_grid[grid_key(ix, iy, iz)].push_back(sidx);
        }
    }
    std::sort(color_seen.begin(), color_seen.end());
    color_seen.erase(std::unique(color_seen.begin(), color_seen.end()), color_seen.end());
    snap.used_colors = std::move(color_seen);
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

    // Align repaired mesh center back to original snapshot coordinate space
    const Vec3f new_center = mv.mesh().bounding_box().center().cast<float>();
    Vec3f shift = snap.bb_center - new_center;
    if (shift.norm() < 1e-4f)
        shift = Vec3f::Zero();
    Transform3d shift_tm = Transform3d::Identity();
    shift_tm.translate(shift.cast<double>());

    mv.mmu_segmentation_facets.reset();
    mv.mmu_segmentation_facets.reserve(static_cast<int>(tri_count));

    // Pass 1: exact ordered (V0, V1, V2) match — safe for subdivided bitstreams
    std::vector<int> unmatched_facets;
    unmatched_facets.reserve(tri_count / 2 + 16);
    for (size_t t = 0; t < tri_count; ++t) {
        const stl_triangle_vertex_indices& idx = its.indices[t];
        const Vec3f a = its.vertices[idx[0]] + shift;
        const Vec3f b = its.vertices[idx[1]] + shift;
        const Vec3f c = its.vertices[idx[2]] + shift;

        const std::string sig = make_tri_signature(a, b, c);
        auto it = snap.exact_map.find(sig);
        if (it != snap.exact_map.end()) {
            mv.mmu_segmentation_facets.set_triangle_from_string(static_cast<int>(t), it->second);
            stats.exact_matches++;
        } else {
            unmatched_facets.push_back(static_cast<int>(t));
        }
    }

    // Pass 2: subdivide vertex-reordered / diagonal-flipped / remeshed triangles via SnapVNTriangleSelector
    if (!unmatched_facets.empty() && !snap.sub_tris.empty() && !snap.used_colors.empty()) {
        constexpr float tol_sq = 0.35f * 0.35f;
        SnapVNTriangleSelector selector(mv.mesh(), 0.35f);
        if (stats.exact_matches > 0)
            selector.deserialize(mv.mmu_segmentation_facets.get_data(), false);

        for (int t : unmatched_facets) {
            const stl_triangle_vertex_indices& idx = its.indices[t];
            const Vec3f a = its.vertices[idx[0]] + shift;
            const Vec3f b = its.vertices[idx[1]] + shift;
            const Vec3f c = its.vertices[idx[2]] + shift;
            Vec3f n = (b - a).cross(c - a);
            const float len = n.norm();
            if (len <= 1e-7f) continue;
            n /= len;

            BoundingBoxf3 bb;
            bb.merge(a.cast<double>());
            bb.merge(b.cast<double>());
            bb.merge(c.cast<double>());

            bool painted_any = false;
            for (int color_idx : snap.used_colors) {
                if (!subtri_aabb_overlaps_color(snap, bb, n, color_idx))
                    continue;
                selector.paint_facet_color(t, snap, shift_tm, n, color_idx, tol_sq);
                painted_any = true;
            }
            if (painted_any)
                stats.projected_matches++;
        }

        mv.mmu_segmentation_facets.set(selector);
    }

    mv.mmu_segmentation_facets.shrink_to_fit();

    // Pass 3 safety fallback: if Pass 1 + Pass 2 left facets empty despite painted sub-triangles
    // (e.g. heavily displaced repaired mesh), assign each facet its nearest painted sub-triangle color.
    if (mv.mmu_segmentation_facets.empty() && !snap.sub_tris.empty() && !snap.used_colors.empty()) {
        SnapVNTriangleSelector fallback_sel(mv.mesh(), 0.4f);
        for (size_t t = 0; t < tri_count; ++t) {
            const stl_triangle_vertex_indices& idx = its.indices[t];
            const Vec3f a = its.vertices[idx[0]] + shift;
            const Vec3f b = its.vertices[idx[1]] + shift;
            const Vec3f c = its.vertices[idx[2]] + shift;
            const Vec3f centroid = (a + b + c) / 3.0f;
            float best_d2 = std::numeric_limits<float>::max();
            int best_color = 0;
            for (const PaintedSubTri& e : snap.sub_tris) {
                const float d2 = point_to_triangle_dist_sq(centroid, e.a, e.b, e.c);
                if (d2 < best_d2) {
                    best_d2 = d2;
                    best_color = e.color_idx;
                }
            }
            if (best_color > 0) {
                fallback_sel.set_facet(static_cast<int>(t), static_cast<EnforcerBlockerType>(best_color));
                stats.projected_matches++;
            }
        }
        mv.mmu_segmentation_facets.set(fallback_sel);
        mv.mmu_segmentation_facets.shrink_to_fit();
    }

    mv.mmu_segmentation_facets.touch();

#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA")) {
        const std::string log_path = std::string(appdata) + "\\Snapmakerslicer-Vietnam\\snapvn_autofix.log";
        if (FILE* lf = std::fopen(log_path.c_str(), "a")) {
            std::fprintf(lf,
                "restore_volume_colors tris=%zu snap_entries=%zu snap_subtris=%zu used_colors=%zu "
                "shift=(%.3f,%.3f,%.3f) exact=%zu proj=%zu final_empty=%d\n",
                tri_count, snap.entries.size(), snap.sub_tris.size(), snap.used_colors.size(),
                shift.x(), shift.y(), shift.z(), stats.exact_matches, stats.projected_matches,
                mv.mmu_segmentation_facets.empty() ? 1 : 0);
            std::fclose(lf);
        }
    }
#endif

    const size_t preserved = stats.exact_matches + stats.projected_matches;
    stats.preserved_percent = tri_count > 0 ? (100.0 * static_cast<double>(preserved) / static_cast<double>(tri_count)) : 100.0;
    return stats;
}

inline bool repair_volume_preserve_color(ModelVolume& mv) {
    if (!mv.is_model_part())
        return false;
    try {
        const ColorSnapshot snap = snapshot_volume_colors(mv);
        TriangleMesh src(mv.mesh());
        if (src.empty())
            return false;
        const std::string tmp_dir =
#ifdef _WIN32
            boost::nowide::narrow(boost::filesystem::temp_directory_path().wstring());
#else
            boost::filesystem::temp_directory_path().string();
#endif
        const std::string tmp_stl = tmp_dir + "/snapvn_repair_" +
            std::to_string(std::time(nullptr)) + "_" + std::to_string(reinterpret_cast<uintptr_t>(&mv)) + ".stl";
        if (!src.write_binary(tmp_stl.c_str()))
            return false;
        TriangleMesh repaired;
        const bool ok = repaired.ReadSTLFile(tmp_stl.c_str(), true);
        std::remove(tmp_stl.c_str());
        if (!ok || repaired.empty())
            return false;
        mv.set_mesh(std::move(repaired));
        mv.calculate_convex_hull();
        mv.invalidate_convex_hull_2d();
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
