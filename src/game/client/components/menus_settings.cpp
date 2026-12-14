/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "menus.h"

#include <base/dbg.h>
#include <base/math.h>
#include <base/str.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <game/client/components/menu_background.h>
#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/localization.h>

void CMenus::SetNeedSendInfo()
{
	if(m_Dummy)
		m_NeedSendDummyinfo = true;
	else
		m_NeedSendinfo = true;
}

void CMenus::RenderSettings(CUIRect MainView)
{
	// AClient: assets editor takes over the whole screen while open
	if(m_AssetsEditorState.m_Open && m_AssetsEditorState.m_ExploreSide >= 0 && !Ui()->IsPopupOpen() && Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		m_AssetsEditorState.m_ExploreSide = -1;
	if(m_AssetsEditorState.m_Open && m_AssetsEditorState.m_ExploreSide < 0 && g_Config.m_UiSettingsPage == SETTINGS_ASSETS)
	{
		RenderAssetsEditorScreen(*Ui()->Screen());
		return;
	}

	// render background
	CUIRect Button, TabBar, RestartBar;
	const bool Structured = IsStructuredUi();
	MainView.VSplitRight(Structured ? 134.0f : 120.0f, &MainView, &TabBar);

	const char *apTabs[SETTINGS_LENGTH] = {

		Localize("General"),
		Client()->IsSixup() ? "Tee 0.7" : Localize("Tee"),
		Localize("Appearance"),
		Localize("Controls"),
		Localize("Graphics"),
		Localize("Sound"),
		Localize("DDNet"),
		Localize("Assets"),
		TCLocalize("TClient"), // TClient
		"AClient", // AClient
		Localize("Profiles"), // TClient
		Localize("Configs"), // TClient
		Localize("Credits")};
	static CButtonContainer s_aTabButtons[SETTINGS_LENGTH];

	if(Structured)
	{
		const auto Theme = GetActiveTheme();
		MainView.Draw(Theme.m_Border, IGraphics::CORNER_BL, 10.0f);
		CUIRect InnerMain = MainView;
		InnerMain.Margin(1.0f, &InnerMain);
		InnerMain.w += 1.0f;
		InnerMain.Draw(ms_ColorTabbarActive, IGraphics::CORNER_BL, 9.0f);
		MainView.Margin(20.0f, &MainView);

		TabBar.Draw(Theme.m_Border, IGraphics::CORNER_BR, 10.0f);
		CUIRect InnerRail = TabBar;
		InnerRail.HSplitTop(1.0f, nullptr, &InnerRail);
		InnerRail.HSplitBottom(1.0f, &InnerRail, nullptr);
		InnerRail.VSplitRight(1.0f, &InnerRail, nullptr);
		InnerRail.Draw(Theme.m_RailBg, IGraphics::CORNER_BR, 9.0f);

		CUIRect RailDivider;
		TabBar.VSplitLeft(1.0f, &RailDivider, nullptr);
		RailDivider.Draw(Theme.m_Border, IGraphics::CORNER_NONE, 0.0f);

		TabBar.Margin(6.0f, &TabBar);
		const float RowGap = 2.0f;
		const float TabHeight = std::min(26.0f, (TabBar.h - RowGap * (SETTINGS_LENGTH - 1)) / (float)SETTINGS_LENGTH);
		for(int i = 0; i < SETTINGS_LENGTH; i++)
		{
			if(i > 0)
				TabBar.HSplitTop(RowGap, nullptr, &TabBar);
			TabBar.HSplitTop(TabHeight, &Button, &TabBar);
			const bool Active = (g_Config.m_UiSettingsPage == i);
			const bool Hovered = (Ui()->HotItem() == &s_aTabButtons[i]);
			if(Active)
			{
				const ColorRGBA ActiveBorder = IsOledUi() ? Theme.m_Border : Theme.m_Accent.WithAlpha(Theme.m_IsLight ? 0.45f : 0.30f);
				Button.Draw(ActiveBorder, IGraphics::CORNER_ALL, 6.0f);
				CUIRect InnerBtn;
				Button.Margin(1.0f, &InnerBtn);
				InnerBtn.Draw(Theme.m_IsLight ? Theme.m_ButtonHover : (IsOledUi() ? ColorRGBA(0.11f, 0.11f, 0.14f, 0.96f) : Theme.m_ButtonHover.WithAlpha(0.72f)), IGraphics::CORNER_ALL, 5.0f);
				CUIRect Indicator;
				InnerBtn.VSplitLeft(3.5f, nullptr, &Indicator);
				Indicator.VSplitLeft(2.5f, &Indicator, nullptr);
				const float PillVMargin = std::clamp(Indicator.h * 0.24f, 4.0f, 7.0f);
				Indicator.HMargin(PillVMargin, &Indicator);
				Indicator.Draw(Theme.m_Accent, IGraphics::CORNER_ALL, 1.25f);
			}
			else if(Hovered)
			{
				Button.Draw(Theme.m_ButtonHover.WithAlpha(Theme.m_IsLight ? 0.95f : 0.45f), IGraphics::CORNER_ALL, 6.0f);
			}

			CUIRect LabelRect = Button;
			LabelRect.VSplitLeft(13.0f, nullptr, &LabelRect);
			TextRender()->TextColor((Active || Hovered) ? Theme.m_TextPrimary : Theme.m_TextMuted);
			Ui()->DoLabel(&LabelRect, apTabs[i], TabHeight * CUi::ms_FontmodHeight * 0.85f, TEXTALIGN_ML);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
			if(Ui()->DoButtonLogic(&s_aTabButtons[i], Active, &Button, BUTTONFLAG_LEFT))
				g_Config.m_UiSettingsPage = i;
		}
	}
	else
	{
		MainView.Draw(ms_ColorTabbarActive, IGraphics::CORNER_B, 10.0f);
		MainView.Margin(20.0f, &MainView);

		TabBar.HSplitTop(50.0f, &Button, &TabBar);
		Button.Draw(ms_ColorTabbarActive, IGraphics::CORNER_BR, 10.0f);

		for(int i = 0; i < SETTINGS_LENGTH; i++)
		{
			TabBar.HSplitTop(10.0f, nullptr, &TabBar);
			TabBar.HSplitTop(26.0f, &Button, &TabBar);
			if(DoButton_MenuTab(&s_aTabButtons[i], apTabs[i], g_Config.m_UiSettingsPage == i, &Button, IGraphics::CORNER_R, &m_aAnimatorsSettingsTab[i]))
				g_Config.m_UiSettingsPage = i;
		}
	}

	const bool NeedRestart = m_NeedRestartGraphics || m_NeedRestartSound || m_NeedRestartUpdate;
	if(NeedRestart)
	{
		MainView.HSplitBottom(20.0f, &MainView, &RestartBar);
		MainView.HSplitBottom(10.0f, &MainView, nullptr);
	}

	// AClient: leaving the assets page while picking an asset returns to the editor
	if(m_AssetsEditorState.m_Open && m_AssetsEditorState.m_ExploreSide >= 0 && g_Config.m_UiSettingsPage != SETTINGS_ASSETS)
		m_AssetsEditorState.m_ExploreSide = -1;

	if(g_Config.m_UiSettingsPage == SETTINGS_LANGUAGE)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_LANGUAGE);
		static int s_CurGeneralSubTab = 0;
		CUIRect SubTabBar, SubTabButton;
		MainView.HSplitTop(20.0f, &SubTabBar, &MainView);
		const float SubTabWidth = SubTabBar.w / 2.0f;
		static CButtonContainer s_aGeneralSubTabs[2] = {};
		const char *apGeneralSubTabs[2] = {Localize("General"), Localize("Language")};
		for(int SubTab = 0; SubTab < 2; ++SubTab)
		{
			SubTabBar.VSplitLeft(SubTabWidth, &SubTabButton, &SubTabBar);
			const int Corners = SubTab == 0 ? IGraphics::CORNER_L : IGraphics::CORNER_R;
			if(DoButton_MenuTab(&s_aGeneralSubTabs[SubTab], apGeneralSubTabs[SubTab], s_CurGeneralSubTab == SubTab, &SubTabButton, Corners, nullptr, nullptr, nullptr, nullptr, 4.0f))
				s_CurGeneralSubTab = SubTab;
		}
		MainView.HSplitTop(10.0f, nullptr, &MainView);
		if(s_CurGeneralSubTab == 0)
		{
			GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_GENERAL);
			RenderSettingsGeneral(MainView);
		}
		else
		{
			GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_LANGUAGE);
			RenderLanguageSettings(MainView);
		}
	}
	else if(false && g_Config.m_UiSettingsPage == SETTINGS_LANGUAGE)
	{
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_GENERAL)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_GENERAL);
		RenderSettingsGeneral(MainView);
	}

	else if(g_Config.m_UiSettingsPage == SETTINGS_TEE)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_TEE);
		if(Client()->IsSixup())
			RenderSettingsTee7(MainView);
		else
			RenderSettingsTee(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_APPEARANCE)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_APPEARANCE);
		RenderSettingsAppearance(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_CONTROLS)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_CONTROLS);
		m_MenusSettingsControls.Render(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_GRAPHICS)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_GRAPHICS);
		RenderSettingsGraphics(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_SOUND)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_SOUND);
		RenderSettingsSound(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_DDNET)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_DDNET);
		RenderSettingsDDNet(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_ASSETS)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_ASSETS);
		RenderSettingsAssets(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_TCLIENT) // TClient
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_LANGUAGE);
		RenderSettingsTClient(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_ACLIENT) // AClient
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_GENERAL);
		RenderSettingsAClient(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_PROFILES) // TClient
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_GENERAL);
		RenderSettingsTClientProfiles(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_CONFIGS) // TClient
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_PLAYER);
		RenderSettingsTClientConfigs(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_CREDITS)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_CREDITS);
		RenderSettingsCredits(MainView);
	}
	else
	{
		dbg_assert_failed("ui_settings_page invalid");
	}

	if(NeedRestart)
	{
		CUIRect RestartWarning, RestartButton;
		RestartBar.VSplitRight(125.0f, &RestartWarning, &RestartButton);
		RestartWarning.VSplitRight(10.0f, &RestartWarning, nullptr);
		if(m_NeedRestartUpdate)
		{
			TextRender()->TextColor(1.0f, 0.4f, 0.4f, 1.0f);
			Ui()->DoLabel(&RestartWarning, Localize("DDNet Client needs to be restarted to complete update!"), 14.0f, TEXTALIGN_ML);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);
		}
		else
		{
			Ui()->DoLabel(&RestartWarning, Localize("You must restart the game for all settings to take effect."), 14.0f, TEXTALIGN_ML);
		}

		static CButtonContainer s_RestartButton;
		if(DoButton_Menu(&s_RestartButton, Localize("Restart"), 0, &RestartButton))
		{
			if(Client()->State() == IClient::STATE_ONLINE || GameClient()->Editor()->HasUnsavedData())
			{
				m_Popup = POPUP_RESTART;
			}
			else
			{
				Client()->Restart();
			}
		}
	}
}

bool CMenus::RenderHslaScrollbars(CUIRect *pRect, unsigned int *pColor, bool Alpha, float DarkestLight)
{
	const unsigned PrevPackedColor = *pColor;
	ColorHSLA Color(*pColor, Alpha);
	const ColorHSLA OriginalColor = Color;
	const char *apLabels[] = {Localize("Hue"), Localize("Sat."), Localize("Lht."), Localize("Alpha")};
	const float SizePerEntry = 20.0f;
	const float MarginPerEntry = 5.0f;
	const float PreviewMargin = 2.5f;
	const float PreviewHeight = 40.0f + 2 * PreviewMargin;
	const float OffY = (SizePerEntry + MarginPerEntry) * (3 + (Alpha ? 1 : 0)) - PreviewHeight;

	CUIRect Preview;
	pRect->VSplitLeft(PreviewHeight, &Preview, pRect);
	Preview.HSplitTop(OffY / 2.0f, nullptr, &Preview);
	Preview.HSplitTop(PreviewHeight, &Preview, nullptr);

	static const unsigned int *s_apPreviewKeys[32] = {};
	static char s_aPreviewIds[32] = {};
	const void *pPreviewId = &s_aPreviewIds[0];
	for(size_t Slot = 0; Slot < std::size(s_apPreviewKeys); Slot++)
	{
		if(s_apPreviewKeys[Slot] == pColor || s_apPreviewKeys[Slot] == nullptr)
		{
			s_apPreviewKeys[Slot] = pColor;
			pPreviewId = &s_aPreviewIds[Slot];
			break;
		}
	}

	static unsigned int *s_pActivePopupColor = nullptr;
	static ColorHSVA s_LastPopupHsva;
	const ColorRGBA UnclampedRgba = color_cast<ColorRGBA>(Color.UnclampLighting(DarkestLight));
	const ColorRGBA BorderColor = ColorRGBA(0.15f, 0.15f, 0.15f, 1.0f).WithAlpha(1.0f);
	const bool HoveredOrActive = Ui()->HotItem() == pPreviewId || (Ui()->IsPopupOpen(&m_ColorPickerPopupContext) && s_pActivePopupColor == pColor);
	Preview.Draw(HoveredOrActive ? ColorRGBA(0.35f, 0.35f, 0.35f, 1.0f) : BorderColor, IGraphics::CORNER_ALL, 4.0f + PreviewMargin);
	{
		CUIRect InnerPreview;
		Preview.Margin(PreviewMargin, &InnerPreview);
		InnerPreview.Draw(UnclampedRgba, IGraphics::CORNER_ALL, 4.0f + PreviewMargin);
	}

	if(Ui()->DoButtonLogic(pPreviewId, 0, &Preview, BUTTONFLAG_LEFT))
	{
		const ColorHSLA UnclampedHsla = Color.UnclampLighting(DarkestLight);
		s_pActivePopupColor = pColor;
		m_ColorPickerPopupContext.m_pHslaColor = nullptr;
		m_ColorPickerPopupContext.m_HslaColor = UnclampedHsla;
		m_ColorPickerPopupContext.m_HsvaColor = color_cast<ColorHSVA>(UnclampedHsla);
		m_ColorPickerPopupContext.m_RgbaColor = color_cast<ColorRGBA>(m_ColorPickerPopupContext.m_HsvaColor);
		m_ColorPickerPopupContext.m_Alpha = Alpha;
		s_LastPopupHsva = m_ColorPickerPopupContext.m_HsvaColor;
		Ui()->ShowPopupColorPicker(Ui()->MouseX(), Ui()->MouseY(), &m_ColorPickerPopupContext);
	}
	else if(Ui()->IsPopupOpen(&m_ColorPickerPopupContext) && s_pActivePopupColor == pColor)
	{
		if(m_ColorPickerPopupContext.m_HsvaColor != s_LastPopupHsva)
		{
			s_LastPopupHsva = m_ColorPickerPopupContext.m_HsvaColor;
			ColorHSLA Picked = color_cast<ColorHSLA>(m_ColorPickerPopupContext.m_HsvaColor);
			if(DarkestLight < 1.0f)
			{
				Picked.l = std::clamp((Picked.l - DarkestLight) / (1.0f - DarkestLight), 0.0f, 1.0f);
			}
			if(!Alpha)
			{
				Picked.a = Color.a;
			}
			Color = Picked;
		}
	}
	else if(!Ui()->IsPopupOpen(&m_ColorPickerPopupContext) && s_pActivePopupColor == pColor)
	{
		s_pActivePopupColor = nullptr;
	}

	auto &&RenderHueRect = [&](CUIRect *pColorRect) {
		float CurXOff = pColorRect->x;
		const float SizeColor = pColorRect->w / 6;

		// red to yellow
		{
			Graphics()->SetColor4(
				ColorRGBA(1, 0, 0, 1),
				ColorRGBA(1, 1, 0, 1),
				ColorRGBA(1, 1, 0, 1),
				ColorRGBA(1, 0, 0, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		// yellow to green
		CurXOff += SizeColor;
		{
			Graphics()->SetColor4(
				ColorRGBA(1, 1, 0, 1),
				ColorRGBA(0, 1, 0, 1),
				ColorRGBA(0, 1, 0, 1),
				ColorRGBA(1, 1, 0, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		CurXOff += SizeColor;
		// green to turquoise
		{
			Graphics()->SetColor4(
				ColorRGBA(0, 1, 0, 1),
				ColorRGBA(0, 1, 1, 1),
				ColorRGBA(0, 1, 1, 1),
				ColorRGBA(0, 1, 0, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		CurXOff += SizeColor;
		// turquoise to blue
		{
			Graphics()->SetColor4(
				ColorRGBA(0, 1, 1, 1),
				ColorRGBA(0, 0, 1, 1),
				ColorRGBA(0, 0, 1, 1),
				ColorRGBA(0, 1, 1, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		CurXOff += SizeColor;
		// blue to purple
		{
			Graphics()->SetColor4(
				ColorRGBA(0, 0, 1, 1),
				ColorRGBA(1, 0, 1, 1),
				ColorRGBA(1, 0, 1, 1),
				ColorRGBA(0, 0, 1, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		CurXOff += SizeColor;
		// purple to red
		{
			Graphics()->SetColor4(
				ColorRGBA(1, 0, 1, 1),
				ColorRGBA(1, 0, 0, 1),
				ColorRGBA(1, 0, 0, 1),
				ColorRGBA(1, 0, 1, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}
	};

	auto &&RenderSaturationRect = [&](CUIRect *pColorRect, const ColorRGBA &CurColor) {
		ColorHSLA LeftColor = color_cast<ColorHSLA>(CurColor);
		ColorHSLA RightColor = color_cast<ColorHSLA>(CurColor);

		LeftColor.s = 0.0f;
		RightColor.s = 1.0f;

		const ColorRGBA LeftColorRGBA = color_cast<ColorRGBA>(LeftColor);
		const ColorRGBA RightColorRGBA = color_cast<ColorRGBA>(RightColor);

		Graphics()->SetColor4(LeftColorRGBA, RightColorRGBA, RightColorRGBA, LeftColorRGBA);

		IGraphics::CFreeformItem Freeform(
			pColorRect->x, pColorRect->y,
			pColorRect->x + pColorRect->w, pColorRect->y,
			pColorRect->x, pColorRect->y + pColorRect->h,
			pColorRect->x + pColorRect->w, pColorRect->y + pColorRect->h);
		Graphics()->QuadsDrawFreeform(&Freeform, 1);
	};

	auto &&RenderLightingRect = [&](CUIRect *pColorRect, const ColorRGBA &CurColor) {
		ColorHSLA LeftColor = color_cast<ColorHSLA>(CurColor);
		ColorHSLA RightColor = color_cast<ColorHSLA>(CurColor);

		LeftColor.l = DarkestLight;
		RightColor.l = 1.0f;

		const ColorRGBA LeftColorRGBA = color_cast<ColorRGBA>(LeftColor);
		const ColorRGBA RightColorRGBA = color_cast<ColorRGBA>(RightColor);

		Graphics()->SetColor4(LeftColorRGBA, RightColorRGBA, RightColorRGBA, LeftColorRGBA);

		IGraphics::CFreeformItem Freeform(
			pColorRect->x, pColorRect->y,
			pColorRect->x + pColorRect->w, pColorRect->y,
			pColorRect->x, pColorRect->y + pColorRect->h,
			pColorRect->x + pColorRect->w, pColorRect->y + pColorRect->h);
		Graphics()->QuadsDrawFreeform(&Freeform, 1);
	};

	auto &&RenderAlphaRect = [&](CUIRect *pColorRect, const ColorRGBA &CurColorFull) {
		const ColorRGBA LeftColorRGBA = color_cast<ColorRGBA>(color_cast<ColorHSLA>(CurColorFull).WithAlpha(0.0f));
		const ColorRGBA RightColorRGBA = color_cast<ColorRGBA>(color_cast<ColorHSLA>(CurColorFull).WithAlpha(1.0f));

		Graphics()->SetColor4(LeftColorRGBA, RightColorRGBA, RightColorRGBA, LeftColorRGBA);

		IGraphics::CFreeformItem Freeform(
			pColorRect->x, pColorRect->y,
			pColorRect->x + pColorRect->w, pColorRect->y,
			pColorRect->x, pColorRect->y + pColorRect->h,
			pColorRect->x + pColorRect->w, pColorRect->y + pColorRect->h);
		Graphics()->QuadsDrawFreeform(&Freeform, 1);
	};

	for(int i = 0; i < 3 + Alpha; i++)
	{
		CUIRect Button, Label;
		pRect->HSplitTop(SizePerEntry, &Button, pRect);
		pRect->HSplitTop(MarginPerEntry, nullptr, pRect);
		Button.VSplitLeft(140.0f, &Label, &Button);
		Label.VMargin(10.0f, &Label);

		Button.Draw(ColorRGBA(0.15f, 0.15f, 0.15f, 1.0f), IGraphics::CORNER_ALL, 1.0f);

		CUIRect Rail;
		Button.Margin(2.0f, &Rail);

		char aBuf[32];

		// Hue
		if(i == 0)
			str_format(aBuf, sizeof(aBuf), "%s: %.1f° (%03d)", apLabels[i], Color[i] * 360.0f, round_to_int(Color[i] * 255.0f));
		// Lht
		else if(i == 2)
		{
			// handle internal light clamping, see `UnclampLighting`
			float Lht = DarkestLight + Color[i] * (1.0f - DarkestLight);
			str_format(aBuf, sizeof(aBuf), "%s: %.1f%% (%03d)", apLabels[i], Lht * 100.0f, round_to_int(Color[i] * 255.0f));
		}
		// Sat and Alpha
		else
			str_format(aBuf, sizeof(aBuf), "%s: %.1f%% (%03d)", apLabels[i], Color[i] * 100.0f, round_to_int(Color[i] * 255.0f));
		Ui()->DoLabel(&Label, aBuf, 12.0f, TEXTALIGN_ML);

		ColorRGBA HandleColor;
		Graphics()->TextureClear();
		Graphics()->TrianglesBegin();
		if(i == 0)
		{
			RenderHueRect(&Rail);
			HandleColor = color_cast<ColorRGBA>(ColorHSLA(Color.h, 1.0f, 0.5f, 1.0f));
		}
		else if(i == 1)
		{
			RenderSaturationRect(&Rail, color_cast<ColorRGBA>(ColorHSLA(Color.h, 1.0f, 0.5f, 1.0f)));
			HandleColor = color_cast<ColorRGBA>(ColorHSLA(Color.h, Color.s, 0.5f, 1.0f));
		}
		else if(i == 2)
		{
			RenderLightingRect(&Rail, color_cast<ColorRGBA>(ColorHSLA(Color.h, Color.s, 0.5f, 1.0f)));
			HandleColor = color_cast<ColorRGBA>(ColorHSLA(Color.h, Color.s, Color.l, 1.0f).UnclampLighting(DarkestLight));
		}
		else if(i == 3)
		{
			RenderAlphaRect(&Rail, color_cast<ColorRGBA>(ColorHSLA(Color.h, Color.s, Color.l, 1.0f).UnclampLighting(DarkestLight)));
			HandleColor = color_cast<ColorRGBA>(Color.UnclampLighting(DarkestLight));
		}
		Graphics()->TrianglesEnd();

		Color[i] = Ui()->DoScrollbarH(&((char *)pColor)[i], &Button, Color[i], &HandleColor);
	}

	if(OriginalColor != Color)
	{
		*pColor = Color.Pack(Alpha);
	}
	return PrevPackedColor != *pColor;
}
