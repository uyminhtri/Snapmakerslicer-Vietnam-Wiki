#include "StateColor.hpp"
#include <cmath>

static bool gDarkMode = false;

static bool operator<(wxColour const &l, wxColour const &r) { return l.GetRGBA() < r.GetRGBA(); }

static std::map<wxColour, wxColour> gDarkColors{
    // Metallic Silver / Titanium Slate theme (replaces pitch-black Dark Mode)
    // Every dark-column hex value MUST remain unique so revert() has no collisions.
    {"#009688", "#00897B"}, // rgb(0, 150, 136)    ORCA accent teal
    {"#1F8EEA", "#2778D2"}, // rgb(31, 142, 234)   Highlight blue
    {"#FF6F00", "#D15B00"}, // rgb(255, 111, 0)    Secondary color
    {"#D01B1B", "#BB2A3A"}, // rgb(208, 27, 27)    Error red
    {"#262E30", "#F2F4F7"}, // rgb(38, 46, 48)     Button text color | Input Text Color
    {"#DFDFDF", "#808A96"}, // rgb(223, 223, 223)  Button Background color
    {"#D4D4D4", "#8F99A5"}, // rgb(212, 212, 212)  Button Background color on Hover
    {"#6B6A6A", "#CBD2DA"}, // rgb(107, 107, 106)  Button Dimmed text
    {"#6B6B6A", "#D2D8E0"}, // rgb(107, 107, 106)  Input box side text
    {"#2C2C2E", "#D6DCE3"}, // rgb(44, 44, 46)     Secondary light text
    {"#6B6B6B", "#BAC2CC"}, // rgb(107, 107, 107)  Disabled Text
    {"#ACACAC", "#A9B2BD"}, // rgb(172, 172, 172)  Disabled Text on boxes | Dimmed Elements
    {"#EEEEEE", "#8B95A1"}, // rgb(238, 238, 238)  Separator Line | Title Line Color
    {"#E8E8E8", "#818B97"}, // rgb(232, 232, 232)  Soft panel fill
    {"#323A3D", "#E9EDF2"}, // rgb(50, 58, 61)     Softer text color
    {"#FFFFFF", "#6E7782"}, // rgb(255, 255, 255)  Window background
    {"#F8F8F8", "#76808C"}, // rgb(248, 248, 248)  Sidebar > Titlebar > Gradient Top
    {"#F1F1F1", "#727C88"}, // rgb(241, 241, 241)  Sidebar > Titlebar > Gradient Bottom
    {"#3B4446", "#7C8692"}, // rgb(59, 68, 70)     Top Bar / Main tab bar bg color
    {"#CECECE", "#89939F"}, // rgb(206, 206, 206)  Sidebar wxPanel bg
    {"#DBFDD5", "#7F8A94"}, // rgb(219, 253, 213)  Legacy combo box fill
    {"#000000", "#FFFFFE"}, // rgb(0, 0, 0)        Mostly Text color wxBlack
    {"#F4F4F4", "#78828E"}, // rgb(244, 244, 244)  Subtle surface
    {"#DBDBDB", "#96A0AC"}, // rgb(219, 219, 219)  Input/Combo Box Border Color
    {"#EDFAF2", "#667D7B"}, // rgb(229, 240, 238)  Legacy focused fill
    {"#323A3C", "#EEF1F5"}, // rgb(50, 58, 60)     Text color used on search list
    {"#303A3C", "#EAEEF2"}, // rgb(48, 58, 60)     Object Table > Column header text color
    {"#FEFFFF", "#67707B"}, // rgb(254, 255, 255)  Side Tabbar bg
    {"#A6A9AA", "#7B848E"}, // rgb(166, 169, 170)  Separator color
    {"#363636", "#D8DDE4"}, // rgb(54, 54, 54)     Sidebar > Parameter Label/Title color
    {"#F0F0F1", "#6B7480"}, // rgb(240, 240, 241)  Disabled element background
    {"#9E9E9E", "#9AA3AE"}, // rgb(158, 158, 158)  Mid neutral
    {"#D7E8DE", "#5C726C"}, // rgb(215, 232, 222)  Legacy BBS
    {"#2B3436", "#CFD5DC"}, // rgb(43, 52, 54)     Icon base tint
    {"#ABABAB", "#ABABAB"},
    {"#D9D9D9", "#646D78"}, // rgb(217, 217, 217)  Sidebar > Toggle button track color
    // ORCA
    {"#BFE1DE", "#567E7B"}, // rgb(191, 225, 222)  Dropdown checked item bg
    {"#E5F0EE", "#637C7A"}, // rgb(229, 240, 238)  Combo / Dropdown focused bg
    // MixedFilamentDialog silver theme
    {"#F8F7F7", "#707985"}, // rgb(248, 247, 247)  Dialog / scrolled content bg
    {"#F0F0F0", "#838D99"}, // rgb(240, 240, 240)  Card borders, dividers
    {"#F3F4F6", "#7D8793"}, // rgb(243, 244, 246)  Internal card dividers
    {"#242424", "#F0F3F6"}, // rgb(36, 36, 36)     Primary text
    {"#4A4A4A", "#DCE1E7"}, // rgb(74, 74, 74)     Secondary text
    {"#8F8F8F", "#C7CED6"}, // rgb(143, 143, 143)  Label text
    {"#EBEBEB", "#87919D"}, // rgb(235, 235, 235)  Slider track bg
    {"#FDE8E8", "#7A4F4F"}, // rgb(253, 232, 232)  Error banner bg
    {"#D32F2F", "#FF8A80"}, // rgb(211, 47, 47)    Error text
    {"#FFF3EB", "#7D624C"}, // rgb(255, 243, 235)  Warning banner bg
    {"#FF842D", "#FFB74D"}, // rgb(255, 132, 45)   Warning text
    {"#B4B4B4", "#9CA6B2"}, // rgb(180, 180, 180)  Preview/strip border
    {"#E7E7E7", "#858F9B"}, // rgb(231, 231, 231)  MixedFilament preview panel bg
    {"#D1D5DC", "#929CA8"}, // rgb(209, 213, 220)  Cancel button border
    {"#FF0000", "#FF6E6E"}, // rgb(255, 0, 0)      Hex input error border
    {"#019687", "#008375"}, // rgb(1, 150, 135)    Confirm button bg
    {"#26A69A", "#008B7D"}, // rgb(38, 166, 154)   Default target/match color
    {"#FEFEFE", "#FEFEFE"}, // rgb(254, 254, 254)  Near-white text
};

std::tuple<double, double, double> StateColor::GetLAB(const wxColour& color) {
    // Convert color to RGB color space
    double r = color.Red() / 255.0;
    double g = color.Green() / 255.0;
    double b = color.Blue() / 255.0;

    // Convert to XYZ color space
    double x = 0.412453*r + 0.357580*g + 0.180423*b;
    double y = 0.212671*r + 0.715160*g + 0.072169*b;
    double z = 0.019334*r + 0.119193*g + 0.950227*b;

    // Normalize XYZ values
    double x_n = x / 0.950456;
    double y_n = y / 1.0;
    double z_n = z / 1.088754;

    // Convert to LAB color space
    double epsilon = 0.008856;
    double kappa = 903.3;
    double fx = (x_n > epsilon) ? cbrt(x_n) : (kappa*x_n + 16.0) / 116.0;
    double fy = (y_n > epsilon) ? cbrt(y_n) : (kappa*y_n + 16.0) / 116.0;
    double fz = (z_n > epsilon) ? cbrt(z_n) : (kappa*z_n + 16.0) / 116.0;

    double l = 116.0 * fy - 16.0;
    double a = 500.0 * (fx - fy);
    double b_lab = 200.0 * (fy - fz);

    return std::tuple<double, double, double>(l, a, b_lab);
}

double StateColor::LAB_Delta_E(const wxColour& color1, const wxColour& color2) {
    auto [l1, a1, b1] = GetLAB(color1);
    auto [l2, a2, b2] = GetLAB(color2);
    return sqrt((l1 - l2) * (l1 - l2) + (a1 - a2) * (a1 - a2) + (b1 - b2) * (b1 - b2));
}

double StateColor::GetColorDifference(const wxColour& color1, const wxColour& color2) {
    return LAB_Delta_E(color1, color2);
}

double StateColor::GetLightness(const wxColour& color) {
    auto [l, a, b_lab] = GetLAB(color);
    return l;
}

// Function to lighten or darken a wxColour using LAB color space
wxColour StateColor::SetLightness(const wxColour& color, double lightness) {
    auto [l, a, b_lab] = GetLAB(color);

    // Clamp lightness value
    l = std::max(0.0, std::min(100.0, lightness));

    // Convert back to XYZ color space
    double fy_3 = (l + 16.0) / 116.0;
    double fx_3 = a / 500.0 + fy_3;
    double fz_3 = fy_3 - b_lab / 200.0;

    double epsilon = 0.008856;
    double kappa = 903.3;
    double x_3 = (fx_3 > epsilon) ? fx_3 * fx_3 * fx_3 : (116.0 * fx_3 - 16.0) / kappa;
    double y_3 = (l > kappa*epsilon) ? fy_3 * fy_3 * fy_3 : l / kappa;
    double z_3 = (fz_3 > epsilon) ? fz_3 * fz_3 * fz_3 : (116.0 * fz_3 - 16.0) / kappa;

    // Denormalize XYZ values
    double x = x_3 * 0.950456;
    double y = y_3 * 1.0;
    double z = z_3 * 1.088754;

    // Convert XYZ to RGB
    double r_new = 3.240479*x - 1.537150*y - 0.498535*z;
    double g_new = -0.969256*x + 1.875992*y + 0.041556*z;
    double b_new = 0.055648*x - 0.204043*y + 1.057311*z;

    // Clamp RGB values
    r_new = std::max(0.0, std::min(1.0, r_new));
    g_new = std::max(0.0, std::min(1.0, g_new));
    b_new = std::max(0.0, std::min(1.0, b_new));

    // Convert back to wxColour
    int r_int = static_cast<int>(r_new * 255);
    int g_int = static_cast<int>(g_new * 255);
    int b_int = static_cast<int>(b_new * 255);

    return wxColour(r_int, g_int, b_int);
}

wxColour StateColor::LightenDarkenColor(const wxColour& color, int amount) {
    auto [l, a, b_lab] = GetLAB(color);

    // Modify lightness
    l += amount;

    // Clamp lightness value
    l = std::max(0.0, std::min(100.0, l));

    // Convert back to XYZ color space
    double fy_3 = (l + 16.0) / 116.0;
    double fx_3 = a / 500.0 + fy_3;
    double fz_3 = fy_3 - b_lab / 200.0;

    double epsilon = 0.008856;
    double kappa = 903.3;
    double x_3 = (fx_3 > epsilon) ? fx_3 * fx_3 * fx_3 : (116.0 * fx_3 - 16.0) / kappa;
    double y_3 = (l > kappa*epsilon) ? fy_3 * fy_3 * fy_3 : l / kappa;
    double z_3 = (fz_3 > epsilon) ? fz_3 * fz_3 * fz_3 : (116.0 * fz_3 - 16.0) / kappa;

    // Denormalize XYZ values
    double x = x_3 * 0.950456;
    double y = y_3 * 1.0;
    double z = z_3 * 1.088754;

    // Convert XYZ to RGB
    double r_new = 3.240479*x - 1.537150*y - 0.498535*z;
    double g_new = -0.969256*x + 1.875992*y + 0.041556*z;
    double b_new = 0.055648*x - 0.204043*y + 1.057311*z;

    // Clamp RGB values
    r_new = std::max(0.0, std::min(1.0, r_new));
    g_new = std::max(0.0, std::min(1.0, g_new));
    b_new = std::max(0.0, std::min(1.0, b_new));

    // Convert back to wxColour
    int r_int = static_cast<int>(r_new * 255);
    int g_int = static_cast<int>(g_new * 255);
    int b_int = static_cast<int>(b_new * 255);

    return wxColour(r_int, g_int, b_int);
}

std::map<wxColour, wxColour> const & StateColor::GetDarkMap()
{
    return gDarkColors;
}

void StateColor::SetDarkMode(bool dark) { gDarkMode = dark; }

inline wxColour darkModeColorFor2(wxColour const &color)
{
    if (!gDarkMode)
        return color;
    auto iter = gDarkColors.find(color);
    wxASSERT(iter != gDarkColors.end());
    if (iter != gDarkColors.end()) return iter->second;
    return color;
}

std::map<wxColour, wxColour> revert(std::map<wxColour, wxColour> const & map)
{
    std::map<wxColour, wxColour> map2;
    for (auto &p : map) map2.emplace(p.second, p.first);
    return map2;
}

wxColour StateColor::lightModeColorFor(wxColour const &color)
{
    static std::map<wxColour, wxColour> gLightColors = revert(gDarkColors);
    auto iter = gLightColors.find(color);
    wxASSERT(iter != gLightColors.end());
    if (iter != gLightColors.end()) return iter->second;
    return color;
}

wxColour StateColor::darkModeColorFor(wxColour const &color) { return darkModeColorFor2(color); }

StateColor::StateColor(wxColour const &color) { append(color, 0); }

StateColor::StateColor(wxString const &color) { append(color, 0); }

StateColor::StateColor(unsigned long color) { append(color, 0); }

void StateColor::append(wxColour const & color, int states)
{
    statesList_.push_back(states);
    colors_.push_back(color);
}

void StateColor::append(wxString const & color, int states)
{
    wxColour c1(color);
    append(c1, states);
}

void StateColor::append(unsigned long color, int states)
{
    if ((color & 0xff000000) == 0)
        color |= 0xff000000;
    wxColour cl; cl.SetRGBA((color & 0xff00ff00) | ((color & 0xff) << 16) | ((color >> 16) & 0xff));
    append(cl, states);
}

void StateColor::clear()
{
    statesList_.clear();
    colors_.clear();
}

int StateColor::states() const
{
    int states = 0;
    for (auto s : statesList_) states |= s;
    states = (states & 0xffff) | (states >> 16);
    if (takeFocusedAsHovered_ && (states & Hovered))
        states |= Focused;
    return states;
}

wxColour StateColor::defaultColor() {
    return colorForStates(0);
}

wxColour StateColor::colorForStates(int states)
{
    bool focused = takeFocusedAsHovered_ && (states & Focused);
    for (int i = 0; i < statesList_.size(); ++i) {
        int s = statesList_[i];
        int on = s & 0xffff;
        int off = s >> 16;
        if ((on & states) == on && (off & ~states) == off) {
            return darkModeColorFor2(colors_[i]);
        }
        if (focused && (on & Hovered)) {
            on |= Focused;
            on &= ~Hovered;
            if ((on & states) == on && (off & ~states) == off) {
                return darkModeColorFor2(colors_[i]);
            }
        }
    }
    return wxColour(0, 0, 0, 0);
}

wxColour StateColor::colorForStatesNoDark(int states)
{
    bool focused = takeFocusedAsHovered_ && (states & Focused);
    for (int i = 0; i < statesList_.size(); ++i) {
        int s = statesList_[i];
        int on = s & 0xffff;
        int off = s >> 16;
        if ((on & states) == on && (off & ~states) == off) {
            return colors_[i];
        }
        if (focused && (on & Hovered)) {
            on |= Focused;
            on &= ~Hovered;
            if ((on & states) == on && (off & ~states) == off) {
                return colors_[i];
            }
        }
    }
    return wxColour(0, 0, 0, 0);
}

int StateColor::colorIndexForStates(int states)
{
    for (int i = 0; i < statesList_.size(); ++i) {
        int s   = statesList_[i];
        int on  = s & 0xffff;
        int off = s >> 16;
        if ((on & states) == on && (off & ~states) == off) { return i; }
    }
    return -1;
}

bool StateColor::setColorForStates(wxColour const &color, int states)
{
    for (int i = 0; i < statesList_.size(); ++i) {
        if (statesList_[i] == states) {
            colors_[i] = color;
            return true;
        }
    }
    return false;
}

void StateColor::setTakeFocusedAsHovered(bool set) { takeFocusedAsHovered_ = set; }
