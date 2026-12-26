# Snapmaker Orca VN v2.4.3 (Native C++ · Snapmaker U1 Edition)

Phiên bản **Snapmaker Orca VN** biên dịch trực tiếp từ mã nguồn C++ của **Snapmaker/OrcaSlicer v2.4.3**, giữ nguyên **giao diện Dark Mode gốc**, Việt hoá toàn bộ (kèm Wiki tiếng Việt), cô lập dữ liệu riêng tại `%APPDATA%\Snapmakerslicer-Vietnam` (không đụng bản gốc), và tích hợp sẵn loạt công cụ nâng cao cho **Snapmaker U1**.

## Tải bộ cài đặt Windows x64 (`.exe`)
👉 **[Tải Snapmaker-Orca-VN-v2.4.3-Setup-x64.exe (145.1 MB)](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/download/v2.4.3-vn/Snapmaker-Orca-VN-v2.4.3-Setup-x64.exe)**

- Hoặc xem tất cả phiên bản tại trang **[Releases](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/tag/v2.4.3-vn)**.
- Bộ cài **Inno Setup 6** tự tạo shortcut Desktop/Start Menu với `--datadir "%APPDATA%\Snapmakerslicer-Vietnam"` và tuỳ chọn đăng ký mở nhanh từ web (`bambustudio://`, `bambustudioopen://`, `orcaslicer://`, `snapmakerorca://`).

## Tính năng mới trong v2.4.3-vn
1. **Giao diện Dark Mode Tiếng Việt đầy đủ (`4,712` chuỗi) + Wiki tiếng Việt**
   - Mặc định mở bằng tiếng Việt (`vi_VN`), khôi phục màu Dark Mode gốc sắc nét dễ nhìn.
   - Bấm link Wiki trong setting tự động mở bản dịch tiếng Việt.
2. **Trợ lý AI mini Offline (`SnapVN-3DPrint-Mini v1.0`)**
   - Mô hình neural TF-IDF Softmax (`35` intent in 3D, `448` mẫu huấn luyện, `2,188` đặc trưng) chạy `< 2ms` trực tiếp trong tab **Trợ lý AI** (giao diện dark mode phong cách Gemini).
   - Hỗ trợ tiếng Việt có dấu / không dấu / tiếng Anh, phối hợp đa ý định (multi-intent), ghi nhớ ngữ cảnh vật liệu & đầu phun, và gắn dữ liệu quét mẫu 3D trực tiếp.
3. **Bộ chuyển đổi `.3mf` 100% Offline (`SnapVN_B2OConverter.hpp` + `SnapVN_B2ODialog.hpp`)**
   - Tự phát hiện file `.3mf` từ **Bambu Studio, Creality Print, Anycubic, PrusaSlicer** và mở hộp thoại tuỳ chọn trước khi nạp vào **Snapmaker U1**.
   - Giữ nguyên toàn bộ setting in (`from = "project"` + `different_settings_to_system`), đồng bộ `nozzle_diameter` cho cả 4 đầu in, tự loại bỏ khoá lỗi `solid_infill_filament: 0`, căn giữa bàn `270×270 mm`, bảo toàn `paint_color`.
4. **Thanh kéo xem từng lớp Layer + Mặt cắt ngang phẳng ngay trong tab `Prepare`**
   - Tích hợp `IMSlider` gốc của Preview ngay trong tab **Prepare**, tự vẽ mặt cắt ngang màu xanh ngọc phẳng khớp chính xác với mô hình (dùng `slice_mesh_ex` + depth test + cập nhật theo vị trí/scale mẫu).
5. **Hollow, Cắt mẫu (Cut) & Autofix / Fix Model — Giữ màu đã tô**
   - **Hollow (OpenVDB SDF)**: độ dày thành theo mm thực tế, giữ 100% màu vỏ ngoài.
   - **Cut & Autofix (`SnapVNTriangleSelector`)**: trích xuất tam giác con hình học bằng `FacetsAnnotation::get_facets()`, tự chia nhỏ lại tam giác bị cắt/remesh để giữ đúng từng dải màu (kể cả trên khối ít tam giác).
   - **Windows 3D Printing SDK (Netfabb) thật**: đã bật `HAS_WIN10SDK` và tích hợp chế độ chạy nền không dùng `ProgressDialog` (`fix_model_by_win10_sdk_silent`) để vá sạch cạnh không đa tạp mà không bị tự hủy.
6. **Tối ưu Profile Snapmaker U1**
   - **Adaptive Bed Mesh**: `BED_MESH_CALIBRATE ADAPTIVE=1 ADAPTIVE_MARGIN=5` cho cả 4 cỡ đầu phun (`0.2 / 0.4 / 0.6 / 0.8`).
   - **Chống gãy tháp đa sắc (Creality / Cone + Rib + Brim chamfer)** mặc định & nút 1 chạm trong tab Trợ lý AI.
   - **Overhang cao**: tối ưu tốc độ `50 / 30 / 20 / 10 mm/s`, `overhang_reverse`, `extra_perimeters_on_overhangs`, quạt `100%` và `Tree(auto)` support.
7. **Tab `MakerWorld` & `Snapmaker Space` (WebView2)**
   - Hỗ trợ **Single-Instance Forwarding**: bấm mở từ trình duyệt ngoài tự nạp thẳng vào cửa sổ đang mở.

## Yêu cầu hệ thống
- Windows 10 / 11 (64-bit)
- Microsoft Edge WebView2 Runtime (thường có sẵn trên Windows 10/11)
