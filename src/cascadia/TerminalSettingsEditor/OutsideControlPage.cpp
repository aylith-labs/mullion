// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "OutsideControlPage.h"
#include "OutsideControlPage.g.cpp"
#include "OutsideControlViewModel.g.cpp"

#include "OutsidePrograms.h"

#include <LibraryResources.h>
#include "../WinRTUtils/inc/Utils.h"

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    // In the order of the rows, of the choices, and of the items of the boxes.
    static constexpr std::array Kinds{ OutsideKind::See, OutsideKind::Type, OutsideKind::Act, OutsideKind::Front };
    static constexpr std::array Rules{ OutsideRule::Allow, OutsideRule::Ask, OutsideRule::Block };
    static constexpr std::array NoAnswerTimes{ 30u, 60u, 120u, 300u };
    static constexpr std::array AllowAllMinutes{ 15u, 60u, 240u, 720u };
    static constexpr std::array<std::array<OutsideRule, 4>, 3> Presets{ {
        { OutsideRule::Allow, OutsideRule::Ask, OutsideRule::Ask, OutsideRule::Ask },
        { OutsideRule::Ask, OutsideRule::Ask, OutsideRule::Ask, OutsideRule::Ask },
        { OutsideRule::Allow, OutsideRule::Allow, OutsideRule::Allow, OutsideRule::Allow },
    } };

    // Where `wanted` is in `all`, or -1.
    static int32_t _indexOf(const auto& all, const auto& wanted)
    {
        const auto found = std::find(all.begin(), all.end(), wanted);
        return found == all.end() ? -1 : gsl::narrow_cast<int32_t>(found - all.begin());
    }

    OutsideControlViewModel::OutsideControlViewModel(Model::CascadiaSettings settings) :
        _settings{ settings }
    {
    }

    OutsideControlPage::OutsideControlPage()
    {
        InitializeComponent();
    }

    void OutsideControlPage::OnNavigatedTo(const NavigationEventArgs& e)
    {
        const auto args = e.Parameter().as<Editor::NavigateToPageArgs>();
        _ViewModel = args.ViewModel().as<Editor::OutsideControlViewModel>();
        _windowRoot = args.WindowRoot();
        _control = OutsideControl::SharedInstance();
        BringIntoViewWhenLoaded(args.ElementToFocus());

        const auto weakThis = get_weak();
        OutsideSettings::Host host;
        host.showActivity = [weakThis](const winrt::hstring& search) {
            if (const auto page = weakThis.get())
            {
                page->_ViewModel.ShowActivity(search);
            }
        };
        host.askTest = [weakThis]() {
            if (const auto page = weakThis.get())
            {
                page->_ViewModel.AskTest();
            }
        };
        host.chooseFile = [weakThis]() {
            if (const auto page = weakThis.get())
            {
                page->_chooseFile();
            }
        };
        _programs = OutsideSettings::Programs::Make(_control, std::move(host));
        OutsidePrograms().Content(_programs->Root());

        // On any thread, whenever a program asks or somebody answers.
        _changedRevoker = _control.Changed(winrt::auto_revoke, [weakThis, dispatcher = Dispatcher()](auto&&, auto&&) {
            dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Low, [weakThis]() {
                if (const auto page = weakThis.get())
                {
                    page->_refresh();
                }
            });
        });
        _enabledRevoker = _ViewModel.PropertyChanged(winrt::auto_revoke, [weakThis](auto&&, const Data::PropertyChangedEventArgs& changed) {
            if (const auto page = weakThis.get(); page && changed.PropertyName() == L"ControlPipeEnabled")
            {
                page->_enable();
            }
        });
        // "4 min ago" gets older by itself.
        _timer.Interval(std::chrono::seconds{ 30 });
        _timer.Tick([weakThis](auto&&, auto&&) {
            if (const auto page = weakThis.get())
            {
                page->_refresh();
            }
        });
        _timer.Start();
        ActualThemeChanged([weakThis](auto&&, auto&&) {
            if (const auto page = weakThis.get())
            {
                page->_rulesDrawn.clear();
                page->_untilDrawn = -1;
                page->_refresh();
            }
        });

        _refresh();
        _enable();

        TraceLoggingWrite(
            g_hTerminalSettingsEditorProvider,
            "NavigatedToPage",
            TraceLoggingDescription("Event emitted when the user navigates to a page in the settings UI"),
            TraceLoggingValue("outsideControl", "PageId", "The identifier of the page that was navigated to"),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
            TelemetryPrivacyDataTag(PDT_ProductAndServiceUsage));
    }

    void OutsideControlPage::OnNavigatedFrom(const NavigationEventArgs& /*e*/)
    {
        _changedRevoker.revoke();
        _enabledRevoker.revoke();
        _timer.Stop();
    }

    void OutsideControlPage::_refresh()
    {
        const auto was = std::exchange(_setting, true);
        const auto done = wil::scope_exit([&]() { _setting = was; });

        const auto broken = _control.BrokenFile();
        BrokenFile().IsOpen(!broken.empty());
        if (!broken.empty())
        {
            BrokenFile().Message(winrt::hstring{ RS_fmt(L"OutsideControlPage_BrokenMore", std::wstring_view{ broken }) });
        }

        const auto failed = _control.SaveError();
        NotSaved().IsOpen(failed != 0);
        if (failed != 0)
        {
            NotSaved().Message(winrt::hstring{ RS_fmt(L"OutsideControlPage_NotSavedMore", std::wstring_view{ winrt::hresult_error{ HRESULT_FROM_WIN32(failed) }.message() }) });
        }

        _drawRules();
        NoAnswer().SelectedIndex(_indexOf(NoAnswerTimes, _control.NoAnswerSeconds()));
        Behind().SelectedIndex(static_cast<int32_t>(_control.Behind()));
        _drawAllowAll();
        _programs->Refresh();
    }

    void OutsideControlPage::_drawRules()
    {
        std::array<OutsideRule, 4> now{};
        std::transform(Kinds.begin(), Kinds.end(), now.begin(), [&](OutsideKind kind) { return _control.RuleFor(kind); });

        const auto preset = _indexOf(Presets, now);
        // Something to be shown, not something to choose.
        PresetMix().Visibility(preset < 0 ? Visibility::Visible : Visibility::Collapsed);
        Preset().SelectedIndex(preset < 0 ? gsl::narrow_cast<int32_t>(Presets.size()) : preset);

        if (std::equal(now.begin(), now.end(), _rulesDrawn.begin(), _rulesDrawn.end()))
        {
            return;
        }
        _rulesDrawn.assign(now.begin(), now.end());

        const std::array rows{ OutsideSeeRule(), OutsideTypeRule(), OutsideActRule(), OutsideFrontRule() };
        const std::array names{ RS_(L"OutsideControlPage_KindSee"), RS_(L"OutsideControlPage_KindType"), RS_(L"OutsideControlPage_KindAct"), RS_(L"OutsideControlPage_KindFront") };
        const std::vector words{ RS_(L"OutsideControlPage_Allow"), RS_(L"OutsideControlPage_AskWord"), RS_(L"OutsideControlPage_Block") };
        for (size_t i = 0; i < Kinds.size(); ++i)
        {
            // One for each: its resources can belong to one element only.
            const OutsideParts::Kit kit{ ActualTheme() };
            rows[i].Resources(kit.Resources());
            rows[i].Child(OutsideParts::Choices(kit, names[i], words, _indexOf(Rules, now[i]), 30, [weakThis = get_weak(), i](int32_t which) {
                if (const auto page = weakThis.get())
                {
                    // They already show it, and drawing them anew would take
                    // the keyboard away from them.
                    const auto rule = Rules[static_cast<size_t>(which)];
                    page->_rulesDrawn[i] = rule;
                    page->_control.SetRule(Kinds[i], rule);
                    page->_refresh();
                }
            }));
        }
    }

    void OutsideControlPage::_drawAllowAll()
    {
        const auto until = _control.AllowAllUntil();
        if (std::exchange(_untilDrawn, until) == until)
        {
            return;
        }
        OutsideAllowAll().Visibility(until != 0 ? Visibility::Collapsed : Visibility::Visible);
        AllowAllOn().Visibility(until != 0 ? Visibility::Visible : Visibility::Collapsed);
        if (until == 0)
        {
            AllowAllOn().Child(nullptr);
            return;
        }

        using namespace OutsideParts;
        const Kit kit{ ActualTheme() };
        const auto line = Columns({ -1, 0 }, 12);
        line.Padding(Sides(16, 6, 16, 6));
        line.MinHeight(56);
        At(line, 0, kit.Wrapped(kit.Text(Plain(RS_(L"OutsideControlPage_AllAllowed"), { ClockOf(until) }), Tone::WarmText)));
        At(line, 1, TextButton(kit, L"OutsideButton", RS_(L"OutsideControlPage_StopNow"), {}, [weakThis = get_weak()]() {
               if (const auto page = weakThis.get())
               {
                   page->_control.StopAllowAll();
                   page->_refresh();
                   page->AllowAllFor().Focus(FocusState::Programmatic);
               }
           }));
        AllowAllOn().Resources(kit.Resources());
        AllowAllOn().Background(kit.Brush(Tone::Warm));
        AllowAllOn().CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        AllowAllOn().Child(line);
    }

    // With the switch off nothing gets as far as a question. What programs may
    // do stays there to be looked at and changed.
    void OutsideControlPage::_enable()
    {
        const auto asks = _ViewModel.ControlPipeEnabled() && _ViewModel.Asks();
        Preset().IsEnabled(asks);
        for (const auto& card : { OutsideSee(), OutsideType(), OutsideAct(), OutsideFront(), OutsideNoAnswer(), OutsideBehind(), OutsideAllowAll() })
        {
            card.IsEnabled(asks);
        }
        _programs->CanAsk(asks);
    }

    void OutsideControlPage::Preset_SelectionChanged(const IInspectable& /*sender*/, const Controls::SelectionChangedEventArgs& /*e*/)
    {
        const auto chosen = Preset().SelectedIndex();
        if (_setting || !_control || chosen < 0 || chosen >= gsl::narrow_cast<int32_t>(Presets.size()))
        {
            return;
        }
        for (size_t i = 0; i < Kinds.size(); ++i)
        {
            _control.SetRule(Kinds[i], Presets[static_cast<size_t>(chosen)][i]);
        }
        _refresh();
    }

    void OutsideControlPage::NoAnswer_SelectionChanged(const IInspectable& /*sender*/, const Controls::SelectionChangedEventArgs& /*e*/)
    {
        if (const auto chosen = NoAnswer().SelectedIndex(); !_setting && _control && chosen >= 0)
        {
            _control.NoAnswerSeconds(NoAnswerTimes[static_cast<size_t>(chosen)]);
        }
    }

    void OutsideControlPage::Behind_SelectionChanged(const IInspectable& /*sender*/, const Controls::SelectionChangedEventArgs& /*e*/)
    {
        if (const auto chosen = Behind().SelectedIndex(); !_setting && _control && chosen >= 0)
        {
            _control.Behind(static_cast<Model::OutsideBehind>(chosen));
        }
    }

    void OutsideControlPage::AllowAllStart_Click(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        if (const auto chosen = AllowAllFor().SelectedIndex(); chosen >= 0)
        {
            _control.AllowAll(AllowAllMinutes[static_cast<size_t>(chosen)]);
            _refresh();
        }
    }

    winrt::fire_and_forget OutsideControlPage::_chooseFile()
    try
    {
        const auto lifetime = get_strong();
        static constexpr COMDLG_FILTERSPEC types[] = { { L"*.exe", L"*.exe" } };
        static constexpr winrt::guid clientGuid{ 0x6f0f5b0e, 0x3f0c, 0x4c38, { 0x9d, 0x7a, 0x51, 0x4e, 0x2b, 0x64, 0x8f, 0x13 } };

        const auto parent = reinterpret_cast<HWND>(_windowRoot.GetHostingWindow());
        const auto path = co_await OpenFilePicker(parent, [](auto&& dialog) {
            THROW_IF_FAILED(dialog->SetClientGuid(clientGuid));
            THROW_IF_FAILED(dialog->SetFileTypes(ARRAYSIZE(types), types));
            THROW_IF_FAILED(dialog->SetDefaultExtension(L"exe"));
        });
        if (!path.empty())
        {
            _programs->Add(path);
        }
    }
    CATCH_LOG()
}
