# Snapmakerslicer-Vietnam (Native C++ · Base: Snapmaker Orca v2.4.3)

Phiên bản **Snapmakerslicer-Vietnam** biên dịch trực tiếp từ mã nguồn C++ của **Snapmaker/OrcaSlicer v2.4.3**, giữ nguyên **100% giao diện gốc** của Snapmaker Orca, cô lập dữ liệu riêng tại `%APPDATA%\Snapmakerslicer-Vietnam`, và tích hợp sẵn các tính năng mở rộng ngay bên trong ứng dụng:

## Tính năng tích hợp trực tiếp trong C++
1. **Tab `MakerWorld` & `Snapmaker Space` (native WebView2)**
   - Tự động bắt link `bambustudio://`, `bambustudioopen://`, `orcaslicer://`, `snapmakerslicer://`, `snapmaker-orca://` và link `.3mf`.
   - Hỗ trợ **Single-Instance Forwarding**: bấm **Open in Snapmaker Slicer** hoặc **Open in Bambu Studio** trên trình duyệt ngoài sẽ **chuyển tiếp thẳng vào cửa sổ đang mở** (không mở thêm cửa sổ mới).
2. **Thuật toán chuyển đổi `.3mf` 100% Offline (`SnapVN_B2OConverter.hpp`, theo `any2orca` / `b2o.kuzuriao.com`)**
   - Tích hợp sẵn trong **`File → Convert Bambu/Creality .3mf → U1 (Offline)...`**, tab **`Lời khuyên AI`**, và **tự động chạy** trong `Plater::load_files()` / `Plater::load_project()` cho mọi file `.3mf` ngoại.
   - Bảo toàn **byte-for-byte `3D/Objects/*.model`** (100% `paint_color`).
   - Xoá cache/G-code/preset cũ của Bambu Studio, dịch tâm bàn in về **Snapmaker U1 `270×270mm`**, remap `brim_type: "brim_ears"` → `"painted"`, reset `nozzle_volume_type` chuẩn 4 đầu in, ép `filament_diameter = "1.75"`, kẹp tốc độ/gia tốc theo giới hạn máy (`500 mm/s`, `10000/15000 mm/s²`), map preset hệ thống `Generic ... @U1 <nozzle> nozzle`, bù đủ 4 slot filament & tính lại `flush_volumes_matrix`.
3. **Chống gãy tháp đa sắc (Creality Print / Cone + Rib)**
   - Mặc định hệ thống nâng cấp: `wipe_tower_wall_type = Rib`, `prime_tower_enable_framework = true`, `prime_tower_brim_width = 10mm` (chamfer `8mm`), `wipe_tower_rib_width = 10mm`, `wipe_tower_extra_rib_length = 4mm`, `wipe_tower_cone_angle = 35°`, `wipe_tower_max_purge_speed = 60mm/s`.
   - Nút **`Chống gãy tháp (Cone+Rib)`** 1 chạm trong tab **`Lời khuyên AI`** tự điều chỉnh theo chiều cao mẫu (`dz`).
4. **Hollow (Giữ màu 100%) & Fix Model (Giữ màu)** (`SnapVN_ColorStore.hpp`)
   - **Hollow** chạy nhân **OpenVDB SDF gốc (`Slic3r::sla::generate_interior`)** theo **mm thực tế (World-Space)** với `adaptive_quality` chống treo/OOM và khôi phục `mmu_segmentation_facets` **chỉ theo đúng index vỏ ngoài `0 .. num_tris - 1`**.
   - **Fix Model** (`fix_through_netfabb()`) chụp snapshot `mmu_segmentation_facets` trước khi sửa và chiếu lại theo chữ ký đỉnh + tâm/pháp tuyến sau khi sửa.
5. **Tab `Lời khuyên AI`**
   - Quét lưới trực tiếp từ `Plater::model()` (kích thước, tam giác, `badEdges`, overhang `>45°/>60°`, điểm sẵn sàng `/100`), áp dụng cài đặt gợi ý 1 chạm và hỏi đáp tiếng Việt Offline.

## Chạy trên trình duyệt Web (Docker + KasmVNC)
Repository tích hợp sẵn workflow GitHub Actions [build-docker-web.yml](.github/workflows/build-docker-web.yml) tự động biên dịch bản **C++ Linux gốc** của Snapmakerslicer-Vietnam, đóng gói vào Docker image **KasmVNC** và đẩy lên GHCR tại:
```
ghcr.io/uyminhtri/snapmakerslicer-vietnam:latest
```

### Cách nhanh nhất (không cần cài Docker — GitHub Codespaces)
1. Mở repository trên GitHub → bấm **Code → Codespaces → Create codespace on main** (hoặc mở trực tiếp [`https://codespaces.new/uyminhtri/Snapmakerslicer-Vietnam`](https://codespaces.new/uyminhtri/Snapmakerslicer-Vietnam)).
2. Đợi ~30–60 giây để Codespace kéo image `ghcr.io/uyminhtri/snapmakerslicer-vietnam:latest`.
3. Tab trình duyệt cổng **3000** sẽ tự mở thẳng giao diện C++ gốc của **Snapmakerslicer-Vietnam** (nếu trình duyệt chặn popup, mở tab **Ports** → bấm biểu tượng quả cầu 🌐 ở dòng cổng `3000`).

### Chạy trên máy/VPS có Docker
```bash
docker compose up -d
```
Sau đó mở trình duyệt tại `http://localhost:3000` (hoặc `https://localhost:3001`) để dùng **đúng giao diện C++ Snapmakerslicer-Vietnam gốc** ngay trên web.

## Tải bản cài đặt Windows x64
Vào mục **Releases** của repository này để tải `Snapmakerslicer-Vietnam-v2.4.3-Windows-x64.zip`, giải nén và chạy `snapmaker-orca.exe` với tham số:
```bat
snapmaker-orca.exe --datadir "%APPDATA%\Snapmakerslicer-Vietnam"
```
