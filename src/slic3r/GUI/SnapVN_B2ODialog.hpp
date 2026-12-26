#ifndef slic3r_GUI_SnapVN_B2ODialog_hpp_
#define slic3r_GUI_SnapVN_B2ODialog_hpp_

#include "SnapVN_B2OConverter.hpp"

#include <wx/dialog.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/statbox.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/button.h>
#include <wx/panel.h>

#include <boost/filesystem.hpp>
#include <sstream>
#include <iomanip>

namespace Slic3r {
namespace SnapVN {

/**
 * Interactive Offline B2O / Any2Orca conversion dialog (inspired by b2o.kuzuriao.com).
 * Returns:
 *   wxID_OK     -> Convert offline with `out_opts` and load the converted U1 .3mf
 *   wxID_NO     -> Skip conversion and load the original .3mf as-is
 *   wxID_CANCEL -> Abort loading
 */
inline int show_b2o_convert_dialog(wxWindow* parent, const std::string& input_path, B2OOptions& out_opts) {
    B2OInspectInfo info;
    inspect_3mf_for_b2o(input_path, info);

    out_opts = B2OOptions{};
    out_opts.nozzle_label = info.detected_nozzle;

    wxDialog dlg(parent, wxID_ANY,
        wxString::FromUTF8("Chuyển đổi Offline .3mf → Snapmaker U1 (B2O / Any2Orca)"),
        wxDefaultPosition, wxSize(560, -1), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetBackgroundColour(wxColour(0x23, 0x26, 0x2b));
    dlg.SetForegroundColour(wxColour(0xf0, 0xf3, 0xf7));

    auto* root = new wxBoxSizer(wxVERTICAL);

    // Header banner
    auto* header_panel = new wxPanel(&dlg, wxID_ANY);
    header_panel->SetBackgroundColour(wxColour(0x1a, 0x2e, 0x2c));
    auto* hs = new wxBoxSizer(wxVERTICAL);
    auto* title = new wxStaticText(header_panel, wxID_ANY,
        wxString::FromUTF8("⚡ Phát hiện file .3mf từ máy in / phần mềm khác"));
    title->SetForegroundColour(wxColour(0x00, 0xe5, 0xc3));
    wxFont tf = title->GetFont();
    tf.SetPointSize(tf.GetPointSize() + 2);
    tf.SetWeight(wxFONTWEIGHT_BOLD);
    title->SetFont(tf);
    hs->Add(title, 0, wxTOP | wxLEFT | wxRIGHT, 12);

    const std::string fname = boost::filesystem::path(input_path).filename().string();
    std::ostringstream desc_oss;
    desc_oss << "Tệp: " << fname << "\n"
             << "Nguồn phát hiện: " << info.detected_source;
    if (!info.printer_model.empty() && info.printer_model != info.detected_source)
        desc_oss << " (" << info.printer_model << ")";
    desc_oss << "  ·  Layer gốc: " << std::fixed << std::setprecision(2) << info.layer_height << " mm"
             << "  ·  Filament: " << info.filament_count
             << "  ·  Tâm bàn cũ: (" << static_cast<int>(info.bed_cx) << ", " << static_cast<int>(info.bed_cy) << ") mm\n"
             << "Bảo toàn màu tô (paint_color): " << info.paint_tag_count << " tam giác (chạy 100% Offline)";

    auto* desc = new wxStaticText(header_panel, wxID_ANY, wxString::FromUTF8(desc_oss.str()));
    desc->SetForegroundColour(wxColour(0xd7, 0xe3, 0xe0));
    hs->Add(desc, 0, wxALL, 12);
    header_panel->SetSizer(hs);
    root->Add(header_panel, 0, wxEXPAND | wxALL, 12);

    // Nozzle & Quality preset selectors
    auto* preset_grid = new wxFlexGridSizer(2, 2, 10, 14);
    preset_grid->AddGrowableCol(1, 1);

    auto* lbl_noz = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("Đầu phun Snapmaker U1:"));
    lbl_noz->SetForegroundColour(wxColour(0xe6, 0xeb, 0xf2));
    wxArrayString noz_choices;
    noz_choices.Add("0.2");
    noz_choices.Add("0.4");
    noz_choices.Add("0.6");
    noz_choices.Add("0.8");
    auto* ch_noz = new wxChoice(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, noz_choices);
    int noz_sel = noz_choices.Index(wxString::FromUTF8(info.detected_nozzle));
    ch_noz->SetSelection(noz_sel == wxNOT_FOUND ? 1 : noz_sel);

    auto* lbl_qual = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("Preset chất lượng U1:"));
    lbl_qual->SetForegroundColour(wxColour(0xe6, 0xeb, 0xf2));
    wxArrayString qual_choices;
    qual_choices.Add(wxString::FromUTF8("Tự động khớp theo layer gốc"));
    qual_choices.Add("0.12mm Fine");
    qual_choices.Add("0.16mm Optimal");
    qual_choices.Add("0.20mm Standard");
    qual_choices.Add("0.24mm Draft");
    qual_choices.Add("0.28mm Extra Draft");
    auto* ch_qual = new wxChoice(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, qual_choices);
    ch_qual->SetSelection(0);

    preset_grid->Add(lbl_noz, 0, wxALIGN_CENTER_VERTICAL);
    preset_grid->Add(ch_noz, 1, wxEXPAND);
    preset_grid->Add(lbl_qual, 0, wxALIGN_CENTER_VERTICAL);
    preset_grid->Add(ch_qual, 1, wxEXPAND);
    root->Add(preset_grid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);

    // Offline options checkboxes (b2o.kuzuriao.com / any2orca)
    auto* box = new wxStaticBox(&dlg, wxID_ANY, wxString::FromUTF8("Tùy chọn chuyển đổi (b2o.kuzuriao.com — 100% Offline)"));
    box->SetForegroundColour(wxColour(0x98, 0xd8, 0xce));
    auto* bs = new wxStaticBoxSizer(box, wxVERTICAL);

    auto make_cb = [&](const char* label) -> wxCheckBox* {
        auto* cb = new wxCheckBox(box, wxID_ANY, wxString::FromUTF8(label));
        cb->SetValue(true);
        cb->SetForegroundColour(wxColour(0xeb, 0xf0, 0xf5));
        bs->Add(cb, 0, wxALL, 5);
        return cb;
    };

    auto* cb_recenter = make_cb("Căn giữa lại mô hình lên bàn in Snapmaker U1 (270 × 270 mm)");
    auto* cb_drop     = make_cb("Xoá cache / G-code / preset cũ của máy khác (tránh lỗi ảo chiều cao)");
    auto* cb_clamp    = make_cb("Kẹp tốc độ & gia tốc theo giới hạn máy U1 (500 mm/s, 10000 / 15000 mm/s²)");
    auto* cb_pad      = make_cb("Ép đường kính sợi 1.75 mm, bù đủ 4 đầu in (T0–T3) & ma trận xả màu");
    auto* cb_brim     = make_cb("Remap Brim 'brim_ears' → 'painted' & chuẩn hóa 'nozzle_volume_type'");
    auto* cb_tower    = make_cb("Bật sẵn chống gãy tháp đa sắc (Creality / Cone + Rib + Brim 12mm)");

    root->Add(bs, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);

    // Buttons
    auto* btn_row = new wxBoxSizer(wxHORIZONTAL);
    auto* btn_raw = new wxButton(&dlg, wxID_NO, wxString::FromUTF8("Mở nguyên bản (Không chuyển)"));
    auto* btn_cancel = new wxButton(&dlg, wxID_CANCEL, wxString::FromUTF8("Hủy"));
    auto* btn_ok = new wxButton(&dlg, wxID_OK, wxString::FromUTF8("Chuyển đổi Offline & Mở"));
    btn_ok->SetDefault();
    btn_ok->SetBackgroundColour(wxColour(0x00, 0x96, 0x88));
    btn_ok->SetForegroundColour(*wxWHITE);

    btn_row->Add(btn_raw, 0, wxRIGHT, 8);
    btn_row->AddStretchSpacer(1);
    btn_row->Add(btn_cancel, 0, wxRIGHT, 8);
    btn_row->Add(btn_ok, 0);
    root->Add(btn_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 14);

    dlg.SetSizerAndFit(root);
    dlg.CentreOnParent();

    int rc = wxID_CANCEL;
    btn_raw->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { dlg.EndModal(wxID_NO); });
    rc = dlg.ShowModal();

    if (rc == wxID_OK) {
        out_opts.nozzle_label = ch_noz->GetStringSelection().ToUTF8().data();
        const int qs = ch_qual->GetSelection();
        if (qs > 0) {
            const std::string qlabel = ch_qual->GetStringSelection().ToUTF8().data();
            out_opts.print_preset = qlabel + " @Snapmaker U1 (" + out_opts.nozzle_label + " nozzle)";
        } else {
            out_opts.print_preset.clear();
        }
        out_opts.recenter_bed = cb_recenter->GetValue();
        out_opts.drop_foreign_cache = cb_drop->GetValue();
        out_opts.clamp_limits = cb_clamp->GetValue();
        out_opts.pad_4_toolheads = cb_pad->GetValue();
        out_opts.remap_brim_and_nozzle = cb_brim->GetValue();
        out_opts.inject_anti_break_tower = cb_tower->GetValue();
    }

    return rc;
}

} // namespace SnapVN
} // namespace Slic3r

#endif // slic3r_GUI_SnapVN_B2ODialog_hpp_
