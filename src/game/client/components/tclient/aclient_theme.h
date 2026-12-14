#ifndef GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_THEME_H
#define GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_THEME_H

#include <base/color.h>

#include <algorithm>
#include <cstdint>

namespace AcTheme
{
enum EAcUiTheme
{
	AC_THEME_CLASSIC = 0,
	AC_THEME_OLED = 1,
	AC_THEME_DARK = 2,
	AC_THEME_GLASS = 3,
	AC_THEME_LIGHT = 4,
	AC_THEME_HIGH_CONTRAST = 5,
	AC_THEME_CUSTOM = 6,
	AC_THEME_MIDNIGHT_CYAN = 7,
	AC_THEME_COUNT = 8
};

struct SAcThemePalette
{
	int m_Id;
	const char *m_pName;
	const char *m_pDesc;
	bool m_Structured;
	bool m_IsLight;
	ColorRGBA m_PanelBg;
	ColorRGBA m_CardBg;
	ColorRGBA m_RailBg;
	ColorRGBA m_TopBarBg;
	ColorRGBA m_ButtonBg;
	ColorRGBA m_ButtonHover;
	ColorRGBA m_Border;
	ColorRGBA m_BorderStrong;
	ColorRGBA m_Accent;
	ColorRGBA m_OnAccent;
	ColorRGBA m_TextPrimary;
	ColorRGBA m_TextMuted;
	ColorRGBA m_CheckMark;
	ColorRGBA m_SwatchBg;
	ColorRGBA m_SwatchSurface;
	ColorRGBA m_SwatchAccent;
};

constexpr ColorRGBA HexRgb(uint32_t Rgb, float Alpha = 1.0f)
{
	return ColorRGBA(
		((Rgb >> 16) & 0xFF) / 255.0f,
		((Rgb >> 8) & 0xFF) / 255.0f,
		(Rgb & 0xFF) / 255.0f,
		Alpha);
}

inline bool IsStructuredPreset(int Preset)
{
	return Preset == AC_THEME_OLED ||
	       Preset == AC_THEME_DARK ||
	       Preset == AC_THEME_GLASS ||
	       Preset == AC_THEME_LIGHT ||
	       Preset == AC_THEME_HIGH_CONTRAST ||
	       Preset == AC_THEME_MIDNIGHT_CYAN;
}

inline float Luma(const ColorRGBA &C)
{
	return 0.2126f * C.r + 0.7152f * C.g + 0.0722f * C.b;
}

inline ColorRGBA MixRgb(const ColorRGBA &A, const ColorRGBA &B, float T, float Alpha)
{
	const float K = std::clamp(T, 0.0f, 1.0f);
	return ColorRGBA(
		std::clamp(A.r + (B.r - A.r) * K, 0.0f, 1.0f),
		std::clamp(A.g + (B.g - A.g) * K, 0.0f, 1.0f),
		std::clamp(A.b + (B.b - A.b) * K, 0.0f, 1.0f),
		Alpha);
}

inline void ApplyCustomSwatches(SAcThemePalette &Pal, const ColorRGBA &Bg, const ColorRGBA &Surf, const ColorRGBA &Acc, float Opacity)
{
	const float A = std::clamp(Opacity, 0.60f, 0.98f);
	const float CardA = std::min(0.96f, A + 0.04f);
	const float RailA = std::min(0.97f, A + 0.06f);
	const float TopA = std::min(0.96f, A + 0.05f);

	const ColorRGBA BgRgb(Bg.r, Bg.g, Bg.b, 1.0f);
	const ColorRGBA SurfRgb(Surf.r, Surf.g, Surf.b, 1.0f);
	const ColorRGBA AccRgb(Acc.r, Acc.g, Acc.b, 1.0f);

	const bool BgIsLight = Luma(BgRgb) > 0.58f;
	const bool AccIsLight = Luma(AccRgb) > 0.50f;
	const ColorRGBA ContrastTarget = BgIsLight ? ColorRGBA(0.0f, 0.0f, 0.0f, 1.0f) : ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);

	Pal.m_IsLight = BgIsLight;
	Pal.m_PanelBg = BgRgb.WithAlpha(A);
	Pal.m_TopBarBg = MixRgb(BgRgb, ContrastTarget, 0.02f, TopA);
	Pal.m_RailBg = MixRgb(BgRgb, SurfRgb, 0.18f, RailA);
	Pal.m_CardBg = MixRgb(BgRgb, SurfRgb, 0.72f, CardA);
	Pal.m_ButtonBg = SurfRgb.WithAlpha(0.94f);
	Pal.m_ButtonHover = MixRgb(SurfRgb, ContrastTarget, BgIsLight ? 0.14f : 0.12f, 0.96f);
	Pal.m_Border = MixRgb(SurfRgb, ContrastTarget, BgIsLight ? 0.28f : 0.18f, 0.85f);
	Pal.m_BorderStrong = AccRgb.WithAlpha(0.88f);
	Pal.m_Accent = AccRgb.WithAlpha(0.96f);
	Pal.m_OnAccent = AccIsLight ? ColorRGBA(0.05f, 0.05f, 0.06f, 1.0f) : ColorRGBA(0.98f, 0.98f, 0.99f, 1.0f);
	Pal.m_TextPrimary = BgIsLight ? ColorRGBA(0.09f, 0.09f, 0.11f, 1.0f) : ColorRGBA(0.95f, 0.95f, 0.97f, 1.0f);
	Pal.m_TextMuted = BgIsLight ? ColorRGBA(0.32f, 0.34f, 0.39f, 1.0f) : ColorRGBA(0.64f, 0.66f, 0.72f, 1.0f);
	Pal.m_CheckMark = Pal.m_OnAccent;
	Pal.m_SwatchBg = BgRgb;
	Pal.m_SwatchSurface = SurfRgb;
	Pal.m_SwatchAccent = AccRgb;
}

inline SAcThemePalette GetPalette(int Preset, float Opacity)
{
	const float A = std::clamp(Opacity, 0.60f, 0.98f);
	const float CardA = std::min(0.96f, A + 0.04f);
	const float RailA = std::min(0.97f, A + 0.06f);
	const float TopA = std::min(0.96f, A + 0.05f);

	switch(Preset)
	{
	case AC_THEME_OLED:
		return {
			AC_THEME_OLED,
			"OLED Puro",
			"Negro profundo con bordes finos y acento blanco monocromo.",
			true,
			false,
			ColorRGBA(0.0f, 0.0f, 0.0f, A),
			ColorRGBA(0.02f, 0.02f, 0.03f, CardA),
			ColorRGBA(0.0f, 0.0f, 0.0f, RailA),
			ColorRGBA(0.0f, 0.0f, 0.0f, TopA),
			ColorRGBA(0.05f, 0.05f, 0.07f, 0.92f),
			ColorRGBA(0.14f, 0.14f, 0.17f, 0.96f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 0.14f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 0.52f),
			ColorRGBA(0.96f, 0.96f, 0.97f, 0.97f),
			ColorRGBA(0.04f, 0.04f, 0.05f, 1.0f),
			ColorRGBA(0.96f, 0.96f, 0.97f, 1.0f),
			ColorRGBA(0.68f, 0.70f, 0.75f, 1.0f),
			ColorRGBA(0.04f, 0.04f, 0.05f, 1.0f),
			HexRgb(0x000000U),
			HexRgb(0x16161AU),
			HexRgb(0xFFFFFFU),
		};

	case AC_THEME_DARK:
		return {
			AC_THEME_DARK,
			"Obsidiana Dark",
			"Grafito oscuro neutro con acento naranja estilo KoG.",
			true,
			false,
			HexRgb(0x0D0D10U, A),
			HexRgb(0x14141AU, CardA),
			HexRgb(0x0B0B0EU, RailA),
			HexRgb(0x0D0D10U, TopA),
			HexRgb(0x1B1B22U, 0.94f),
			HexRgb(0x25252FU, 0.96f),
			HexRgb(0x32323EU, 0.85f),
			HexRgb(0xED784FU, 0.85f),
			HexRgb(0xEB5C2BU, 0.96f),
			HexRgb(0x0D0D10U, 1.0f),
			HexRgb(0xF1F0ECU, 1.0f),
			HexRgb(0x9A9AA4U, 1.0f),
			HexRgb(0x0D0D10U, 1.0f),
			HexRgb(0x0D0D10U),
			HexRgb(0x1B1B22U),
			HexRgb(0xEB5C2BU),
		};

	case AC_THEME_GLASS:
		return {
			AC_THEME_GLASS,
			"Cristal Violeta",
			"Paneles translúcidos índigo/violeta con contraste suave.",
			true,
			false,
			HexRgb(0x121024U, std::min(0.92f, A)),
			HexRgb(0x1A1734U, std::min(0.95f, CardA)),
			HexRgb(0x0E0D1EU, RailA),
			HexRgb(0x110F24U, TopA),
			HexRgb(0x231F44U, 0.90f),
			HexRgb(0x2F2A5AU, 0.95f),
			HexRgb(0x4D468AU, 0.60f),
			HexRgb(0x8B7CF6U, 0.85f),
			HexRgb(0x7C6FF2U, 0.96f),
			HexRgb(0xFAF6ECU, 1.0f),
			HexRgb(0xFAF6ECU, 1.0f),
			HexRgb(0xB8B5D4U, 1.0f),
			HexRgb(0xFAF6ECU, 1.0f),
			HexRgb(0x121024U),
			HexRgb(0x231F44U),
			HexRgb(0x7C6FF2U),
		};

	case AC_THEME_LIGHT:
		return {
			AC_THEME_LIGHT,
			"Claro Luminoso",
			"Barras y controles luminosos sobre paneles pizarra legibles.",
			true,
			true,
			HexRgb(0x2E333DU, std::min(0.95f, CardA)),
			HexRgb(0x252A33U, std::min(0.96f, CardA)),
			HexRgb(0xEDEAE2U, RailA),
			HexRgb(0xF4F2ECU, TopA),
			HexRgb(0xE6E3DAU, 0.96f),
			HexRgb(0xD8D4C9U, 0.98f),
			HexRgb(0xB8B3A6U, 0.90f),
			HexRgb(0x1D4ED8U, 0.90f),
			HexRgb(0x1D4ED8U, 0.96f),
			HexRgb(0xFFFFFFU, 1.0f),
			HexRgb(0x17171BU, 1.0f),
			HexRgb(0x4A4A55U, 1.0f),
			HexRgb(0xFFFFFFU, 1.0f),
			HexRgb(0xF4F2ECU),
			HexRgb(0x2E333DU),
			HexRgb(0x1D4ED8U),
		};

	case AC_THEME_HIGH_CONTRAST:
		return {
			AC_THEME_HIGH_CONTRAST,
			"Alto Contraste",
			"Negro absoluto, bordes blancos nítidos y acento ámbar.",
			true,
			false,
			HexRgb(0x000000U, 0.98f),
			HexRgb(0x0A0A0AU, 0.98f),
			HexRgb(0x000000U, 0.98f),
			HexRgb(0x000000U, 0.98f),
			HexRgb(0x121212U, 0.98f),
			HexRgb(0x242424U, 0.98f),
			HexRgb(0xFFFFFFU, 0.72f),
			HexRgb(0xFFFFFFU, 1.0f),
			HexRgb(0xFF7A3DU, 1.0f),
			HexRgb(0x000000U, 1.0f),
			HexRgb(0xFFFFFFU, 1.0f),
			HexRgb(0xDCDCDCU, 1.0f),
			HexRgb(0x000000U, 1.0f),
			HexRgb(0x000000U),
			HexRgb(0x141414U),
			HexRgb(0xFF7A3DU),
		};

	case AC_THEME_MIDNIGHT_CYAN:
		return {
			AC_THEME_MIDNIGHT_CYAN,
			"Cian Nocturno",
			"Azul marino abismal con acento cian eléctrico.",
			true,
			false,
			HexRgb(0x070C14U, A),
			HexRgb(0x0C1421U, CardA),
			HexRgb(0x060A11U, RailA),
			HexRgb(0x080E18U, TopA),
			HexRgb(0x111C2DU, 0.94f),
			HexRgb(0x192942U, 0.96f),
			HexRgb(0x274060U, 0.80f),
			HexRgb(0x38BDF8U, 0.88f),
			HexRgb(0x38BDF8U, 0.96f),
			HexRgb(0x06101BU, 1.0f),
			HexRgb(0xF0F6FCU, 1.0f),
			HexRgb(0x8CA2BDU, 1.0f),
			HexRgb(0x06101BU, 1.0f),
			HexRgb(0x070C14U),
			HexRgb(0x111C2DU),
			HexRgb(0x38BDF8U),
		};

	case AC_THEME_CUSTOM:
		return {
			AC_THEME_CUSTOM,
			"Moderno Personalizable",
			"Estilo Dark-Glass con colores editables por el usuario.",
			false,
			false,
			ColorRGBA(0.035f, 0.04f, 0.07f, 0.70f),
			ColorRGBA(0.04f, 0.05f, 0.08f, 0.75f),
			ColorRGBA(0.025f, 0.03f, 0.055f, 0.90f),
			ColorRGBA(0.02f, 0.025f, 0.045f, 0.75f),
			ColorRGBA(0.04f, 0.05f, 0.08f, 0.50f),
			ColorRGBA(0.45f, 0.30f, 0.90f, 0.25f),
			ColorRGBA(0.55f, 0.35f, 0.95f, 0.40f),
			ColorRGBA(0.55f, 0.35f, 0.95f, 0.85f),
			ColorRGBA(0.45f, 0.30f, 0.92f, 0.90f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
			ColorRGBA(0.75f, 0.78f, 0.86f, 1.0f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
			HexRgb(0x0B0E17U),
			HexRgb(0x161B2EU),
			HexRgb(0x7352E8U),
		};

	case AC_THEME_CLASSIC:
	default:
		return {
			AC_THEME_CLASSIC,
			"Clasico (DDNet)",
			"Apariencia clásica original de DDNet.",
			false,
			false,
			ColorRGBA(0.0f, 0.0f, 0.0f, 0.50f),
			ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f),
			ColorRGBA(0.0f, 0.0f, 0.0f, 0.50f),
			ColorRGBA(0.0f, 0.0f, 0.0f, 0.40f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 0.50f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 0.75f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 0.60f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 0.50f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
			ColorRGBA(0.78f, 0.78f, 0.78f, 1.0f),
			ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f),
			HexRgb(0x1C355EU),
			HexRgb(0x28497DU),
			HexRgb(0xE0E0E0U),
		};
	}
}
} // namespace AcTheme

#endif
