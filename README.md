# Snapmaker Orca VN (Native C++ · Snapmaker U1 Edition)

[🇻🇳 Tiếng Việt](#tiếng-việt) · [🇬🇧 English](#english)

## Tiếng Việt

Phiên bản **Snapmaker Orca VN** biên dịch trực tiếp từ mã nguồn C++ của **Snapmaker/OrcaSlicer v2.4.3**, giữ nguyên **giao diện Dark Mode gốc**, Việt hoá toàn bộ (kèm Wiki tiếng Việt), cô lập dữ liệu riêng tại `%APPDATA%\Snapmakerslicer-Vietnam` (không đụng bản gốc), và tích hợp sẵn loạt công cụ nâng cao cho **Snapmaker U1**.

### Tải bộ cài đặt Windows x64 (`.exe`)
**[Tải bộ cài Windows x64 v2.4.3.1 (145,1 MB)](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/download/v2.4.3.1-vn/Snapmaker-Orca-VN-v2.4.3.1-Setup-x64.exe)**

### Tải ứng dụng Android Mobile (`.apk`)
- **Tiếng Việt:** **[Tải APK Android v2.4.3.3 VN (5,76 MB · ARM64 / ARMv7)](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/download/v2.4.3.1-vn/Snapmaker-Orca-VN-Mobile-v2.4.3.3.apk)**
- **English:** **[Tải APK Android v2.4.3.3 EN (5,75 MB · ARM64 / ARMv7)](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/download/v2.4.3.1-vn/Snapmaker-Orca-VN-Mobile-v2.4.3.3-EN.apk)** *(cài song song được với bản Tiếng Việt)*

[Releases – bản mới nhất](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/latest) · [Tất cả phiên bản](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases)

Đóng ứng dụng trước khi cài đè. Nếu tải từ GitHub, chọn tệp `.exe` hoặc `.apk` trong **Assets**. Hai mục **Source code** chỉ chứa mã nguồn.

- Bộ cài **Inno Setup 6** tự tạo shortcut Desktop/Start Menu với `--datadir "%APPDATA%\Snapmakerslicer-Vietnam"` và tuỳ chọn đăng ký mở nhanh từ web (`bambustudio://`, `bambustudioopen://`, `orcaslicer://`, `snapmakerorca://`).

### Lịch sử phát hành

#### v2.4.3.1-vn · Bản vá Windows x64 & Android APK

- **Windows · Lưu dự án:** mở hộp thoại **Lưu thành** cho dự án tạm sau chuyển đổi B2O và xử lý thêm lỗi khi xuất 3MF.
- **Windows · Chuẩn bị:** hoãn dựng lại mặt cắt trong lúc kéo hoặc biến đổi mẫu để giảm giật.
- **Windows · Đa sắc:** cho chỉnh **Độ rộng gân tháp** ở kiểu Gân và Hình nón, giới hạn độ loe và chiều dài gân. Kiểm tra vị trí tháp và vành bám trong **Xem trước** trước khi in.
- **Android APK · Màu `.3mf`:** giải mã đầy đủ cây con `paint_color`, đọc `extruder` theo object/part từ `Metadata/model_settings.config`, hỗ trợ `colorgroup`/`pid`/`p1` và bảng 8 màu nhựa thật; đóng gói vertex 16-byte gọn RAM (giữ 100% tam giác gốc).
- **Android APK · Xem trước 3D & Tháp xả:** xuất preview nhị phân dạng dải tường 3D có đổ bóng + màu nhựa thật, phân bổ ngân sách đều mọi lớp (không mất nửa trên), hiển thị Tháp xả nhựa nguyên khối kèm Brim & gân X, sửa đường chống đỡ nối tắt và tách nút bật/tắt **Chống đỡ** / **Tháp xả**.
- **Android APK · Di chuyển Tháp xả:** thêm nút **Tháp xả**, thẻ chỉnh X/Y/Rộng/Brim, 4 nút góc nhanh và kéo tháp xả trực tiếp bằng tay ngay trong tab **Chuẩn bị**.
- **Android APK (`v2.4.3.2`) · Sửa lỗi lưới Preview & Full thông số:** nâng cấp `stitch_segments_to_paths` (tra cứu 3×3 ô lân cận, nối 2 chiều, ghép đầu hở gần ≤ 2 mm, loại mảnh lạc > 5 mm tránh đa giác phẳng bắc ngang đáy mẫu), đổi sang gom dây cung khép kín không bỏ đoạn tường (hết rỗ lưới trên mẫu 7M+ tam giác), sửa shader `progLineP` (tách lưới bàn in & bề mặt đặc trên/dưới), và mở rộng lên **221 thông số cắt lớp** đầy đủ cho cả 6 mục (Chất lượng, Độ bền, Tốc độ, Chống đỡ, Đa sắc, Khác & Nhựa).
- **Android APK (`v2.4.3.2-EN`) · Bản Tiếng Anh độc lập:** dịch 100% giao diện, 221 thông số cắt lớp, cơ sở tri thức AI mini (35 chủ đề), chuỗi Kotlin & thông báo lỗi C++; dùng package riêng `vn.snapmaker.orcavn.en` để cài song song với bản Tiếng Việt.
- **Android APK (`v2.4.3.3` · VI & EN) · Sửa lần 2 vùng Infill & Support Preview:** ẩn toàn bộ infill chìm khi xem lớp 100%; khi kéo layer chỉ hiện đường Infill trong một lớp sát mặt cắt (khoảng lấy mẫu preview co giãn theo chiều cao mẫu) để không còn bệt cam. Loại bỏ việc tô nguyên vùng Support màu xanh thành mảng đặc; Support Tree / Normal nay hiển thị theo từng đường chạy thực tế dạng dải mảnh, có thể phân biệt lớp Interface và không phủ kín mô hình.

#### v2.4.3-vn · Tính năng ban đầu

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

### Yêu cầu hệ thống
- Windows 10 / 11 (64-bit)
- Microsoft Edge WebView2 Runtime (thường có sẵn trên Windows 10/11)
- Android 8.0 trở lên (API 26+) cho bản `.apk` (ARM64 / ARMv7)

---

## English

**Snapmaker Orca VN** is compiled natively from the **Snapmaker/OrcaSlicer v2.4.3** C++ source code. It preserves the **original Dark Mode UI**, adds full Vietnamese localization (with a Vietnamese Wiki), isolates its user data at `%APPDATA%\Snapmakerslicer-Vietnam` (leaving the original installation untouched), and includes built-in enhancements tailored for the **Snapmaker U1**.

### Downloads

#### Windows x64 Installer (`.exe`)
**[Download Windows x64 Installer v2.4.3.1 (145.1 MB)](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/download/v2.4.3.1-vn/Snapmaker-Orca-VN-v2.4.3.1-Setup-x64.exe)**

#### Android Mobile App (`.apk`)
- **Vietnamese:** **[Download Android APK v2.4.3.3 VN (5.76 MB · ARM64 / ARMv7)](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/download/v2.4.3.1-vn/Snapmaker-Orca-VN-Mobile-v2.4.3.3.apk)**
- **English:** **[Download Android APK v2.4.3.3 EN (5.75 MB · ARM64 / ARMv7)](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/download/v2.4.3.1-vn/Snapmaker-Orca-VN-Mobile-v2.4.3.3-EN.apk)** *(installs side-by-side with the Vietnamese app)*

[Latest Release](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases/latest) · [All Releases](https://github.com/uyminhtri/Snapmakerslicer-Vietnam-Wiki/releases)

Close the application before installing an update over an existing copy. On GitHub, download the `.exe` or `.apk` file under **Assets** (the two **Source code** archives contain source files only).

- The **Inno Setup 6** installer creates Desktop/Start Menu shortcuts using `--datadir "%APPDATA%\Snapmakerslicer-Vietnam"` and optionally registers browser launch protocols (`bambustudio://`, `bambustudioopen://`, `orcaslicer://`, `snapmakerorca://`).

### Release History

#### v2.4.3.1-vn · Windows x64 & Android APK Patch

- **Windows · Project Saving:** opens **Save As** for temporary projects created after B2O conversion and adds safer error handling during 3MF export.
- **Windows · Prepare Viewport:** defers cross-section rebuilds while dragging or transforming models to reduce UI stutter.
- **Windows · Multicolor:** adds editable **Prime Tower Rib Width** for Rib and Cone wall modes and clamps cone flare and rib length to stay within the build plate. Check tower and brim placement in **Preview** before printing.
- **Android APK · `.3mf` Colors:** decodes full `paint_color` subdivision trees, reads per-object/part `extruder` mappings from `Metadata/model_settings.config`, supports `colorgroup`/`pid`/`p1` and an 8-color filament palette; packs vertices into a compact 16-byte layout (preserving 100% of original triangles).
- **Android APK · 3D Preview & Prime Tower:** streams binary preview data (`preview/mesh.bin` + `preview/lines.bin`) as shaded 3D wall strips using actual filament colors, distributes the preview budget evenly across all layers (no missing upper section), renders the solid Prime Tower with brim and X reinforcement ribs, fixes shortcut support lines, and separates **Support** / **Prime Tower** toggles.
- **Android APK · Movable Prime Tower:** adds a **Prime Tower** toolbar button, X/Y/Width/Brim controls, 4 quick bed-corner presets, and direct touch-dragging on the build plate in the **Prepare** tab.
- **Android APK (`v2.4.3.2`) · Preview Mesh Fix & Full Parameters:** upgrades `stitch_segments_to_paths` (3×3 neighbor lookup, bidirectional chaining, closing nearby open chains ≤ 2 mm, discarding stray fragments > 5 mm to prevent flat cross-model chords), replaces short-segment skipping with continuous closed chord chains (eliminating wall holes on 7M+ tri models), fixes `progLineP` grid/solid-surface rendering, and expands slice controls to **221 parameters** across Quality, Strength, Speed, Support, Multicolor, and Others & Filament.
- **Android APK (`v2.4.3.2-EN`) · Standalone English Build:** fully translated UI, 221 slicing parameters, 35-topic offline AI knowledge base, Kotlin strings, and native C++ error messages; uses package `vn.snapmaker.orcavn.en` so it installs side-by-side with the Vietnamese APK.
- **Android APK (`v2.4.3.3` · VI & EN) · Second Infill & Support Preview Fix:** hides all buried infill at 100% view; while scrubbing layers, shows only infill paths within one preview layer below the cut plane (sampling-aware band) to prevent the solid orange blob. Removes the filled green support-area shell; Tree / Normal Support now displays as individual normal toolpath ribbons, with the Interface visually distinguished instead of covering the model.

#### v2.4.3-vn · Initial Features

1. **Full Vietnamese Dark Mode UI (`4,712` strings) + Vietnamese Wiki**
   - Defaults to Vietnamese (`vi_VN`) while restoring the crisp original Dark Mode theme.
   - Setting Wiki links automatically open translated Vietnamese documentation.
2. **Offline Mini AI Assistant (`SnapVN-3DPrint-Mini v1.0`)**
   - Neural TF-IDF Softmax model (`35` 3D-printing intents, `448` training samples, `2,188` features) running in `< 2 ms` inside the **AI Assistant** tab (Gemini-style dark chat UI).
   - Understands accented/unaccented Vietnamese and English, supports multi-intent queries, tracks material and nozzle context, and attaches live 3D model scan metrics.
3. **100% Offline `.3mf` Converter (`SnapVN_B2OConverter.hpp` + `SnapVN_B2ODialog.hpp`)**
   - Automatically detects `.3mf` files from **Bambu Studio, Creality Print, Anycubic, and PrusaSlicer** and prompts with conversion options before importing into **Snapmaker U1**.
   - Preserves print settings (`from = "project"` + `different_settings_to_system`), syncs `nozzle_diameter` across all 4 toolheads, strips invalid `solid_infill_filament: 0`, centers models on the `270×270 mm` bed, and keeps `paint_color` data intact.
4. **Layer Slider + Flat Cross-Section in the `Prepare` Tab**
   - Integrates Preview's native `IMSlider` directly in **Prepare** and renders an exact teal flat cross-section cap matched to the model (`slice_mesh_ex` + depth test + live position/scale updates).
5. **Color-Preserving Hollow, Cut & Autofix / Fix Model**
   - **Hollow (OpenVDB SDF):** real-millimeter wall thickness while keeping 100% of painted outer-shell colors.
   - **Cut & Autofix (`SnapVNTriangleSelector`):** extracts geometric sub-triangles via `FacetsAnnotation::get_facets()` and subdivides cut/remeshed faces to retain color bands even on low-poly meshes.
   - **Native Windows 3D Printing SDK (Netfabb):** compiled with `HAS_WIN10SDK` and silent background repair (`fix_model_by_win10_sdk_silent`) to fix non-manifold edges without cancellation dialogs.
6. **Snapmaker U1 Profile Optimizations**
   - **Adaptive Bed Mesh:** `BED_MESH_CALIBRATE ADAPTIVE=1 ADAPTIVE_MARGIN=5` across all 4 nozzle sizes (`0.2 / 0.4 / 0.6 / 0.8`).
   - **Anti-Break Multicolor Prime Tower (Creality / Cone + Rib + Brim chamfer)** enabled by default, plus a one-tap apply button in the AI Assistant tab.
   - **High Overhangs:** tuned speeds (`50 / 30 / 20 / 10 mm/s`), `overhang_reverse`, `extra_perimeters_on_overhangs`, `100%` cooling fan, and `Tree(auto)` supports.
7. **`MakerWorld` & `Snapmaker Space` Tabs (WebView2)**
   - Supports **Single-Instance Forwarding**: opening links from an external browser imports directly into the currently running window.

### System Requirements
- Windows 10 / 11 (64-bit)
- Microsoft Edge WebView2 Runtime (typically pre-installed on Windows 10/11)
- Android 8.0+ (API 26+) for the `.apk` build (ARM64 / ARMv7)
