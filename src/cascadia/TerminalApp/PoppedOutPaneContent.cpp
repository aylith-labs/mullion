// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "PoppedOutPaneContent.h"
#include "TerminalPage.h"

#include <LibraryResources.h>

using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt::TerminalApp::implementation
{
    // Every place kept in this process, by the content id of its program. Only
    // the UI thread touches it.
    static std::unordered_map<uint64_t, PoppedOutPaneContent*>& _places()
    {
        static std::unordered_map<uint64_t, PoppedOutPaneContent*> places;
        return places;
    }

    PoppedOutPaneContent::PoppedOutPaneContent(const winrt::TerminalApp::TerminalPaneContent& program,
                                               const winrt::Microsoft::Terminal::Control::IContentHandle& handle,
                                               winrt::weak_ref<winrt::TerminalApp::TerminalPage> home) :
        _contentId{ handle.Id() },
        _home{ std::move(home) },
        _handle{ handle }
    {
        _makeRoot();
        _follow(program);
        _places().insert_or_assign(_contentId, this);

        // The program ended, or its window was closed for good: so does its place.
        // Raised from within the closing of the control, hence not right away.
        _closedToken = _handle.Closed([weak = get_weak(), dispatcher = _root.Dispatcher()](auto&&, auto&&) {
            dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak]() {
                if (const auto self{ weak.get() }; self && self->_handle)
                {
                    self->LeaveAndClose();
                }
            });
        });
    }

    PoppedOutPaneContent::~PoppedOutPaneContent()
    {
        Leave();
    }

    winrt::com_ptr<PoppedOutPaneContent> PoppedOutPaneContent::Find(const uint64_t contentId)
    {
        winrt::com_ptr<PoppedOutPaneContent> place;
        if (const auto it = _places().find(contentId); it != _places().end())
        {
            place.copy_from(it->second);
        }
        return place;
    }

    winrt::com_ptr<PoppedOutPaneContent> PoppedOutPaneContent::Find(const winrt::TerminalApp::IPaneContent& content)
    {
        winrt::com_ptr<PoppedOutPaneContent> found;
        for (const auto& [id, place] : _places())
        {
            winrt::com_ptr<PoppedOutPaneContent> candidate;
            candidate.copy_from(place);
            if (content && content == candidate.as<winrt::TerminalApp::IPaneContent>())
            {
                found = std::move(candidate);
                break;
            }
        }
        return found;
    }

    void PoppedOutPaneContent::Arrived(const winrt::TerminalApp::TerminalPaneContent& program, winrt::weak_ref<winrt::TerminalApp::TerminalPage> window)
    {
        _window = std::move(window);
        _follow(program);
    }

    void PoppedOutPaneContent::Leave()
    {
        if (const auto it = _places().find(_contentId); it != _places().end() && it->second == this)
        {
            _places().erase(it);
        }
        if (_handle)
        {
            _handle.Closed(_closedToken);
            _handle = nullptr;
        }
        _titleChanged.revoke();
        _progressChanged.revoke();
        _tabColorChanged.revoke();
        _program = nullptr;
        _window = nullptr;
    }

    void PoppedOutPaneContent::LeaveAndClose()
    {
        const auto strong{ get_strong() };
        Leave();
        CloseRequested.raise(*this, nullptr);
    }

    // Method Description:
    // - Passes on what the program has to say, so that the tab it belongs to
    //   still shows its title and its progress.
    void PoppedOutPaneContent::_follow(const winrt::TerminalApp::TerminalPaneContent& program)
    {
        _program = program;
        const winrt::TerminalApp::IPaneContent content{ program };
        _titleChanged = content.TitleChanged(winrt::auto_revoke, [weak = get_weak()](auto&&, auto&&) {
            if (const auto self{ weak.get() })
            {
                self->TitleChanged.raise(*self, nullptr);
            }
        });
        _progressChanged = content.TaskbarProgressChanged(winrt::auto_revoke, [weak = get_weak()](auto&&, auto&&) {
            if (const auto self{ weak.get() })
            {
                self->TaskbarProgressChanged.raise(*self, nullptr);
            }
        });
        _tabColorChanged = content.TabColorChanged(winrt::auto_revoke, [weak = get_weak()](auto&&, auto&&) {
            if (const auto self{ weak.get() })
            {
                self->TabColorChanged.raise(*self, nullptr);
            }
        });
    }

    void PoppedOutPaneContent::_makeRoot()
    {
        // Parsed rather than built, so that the brushes follow the theme.
        static constexpr std::wstring_view markup{
            LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
                      Background="{ThemeResource ApplicationPageBackgroundThemeBrush}">
                    <StackPanel Margin="12" Spacing="10" HorizontalAlignment="Center" VerticalAlignment="Center">
                        <TextBlock x:Name="Message"
                                   Foreground="{ThemeResource SystemControlForegroundBaseMediumHighBrush}"
                                   TextAlignment="Center" TextWrapping="Wrap" />
                        <StackPanel Orientation="Horizontal" Spacing="8" HorizontalAlignment="Center">
                            <Button x:Name="PutBack" />
                            <Button x:Name="Show" />
                        </StackPanel>
                    </StackPanel>
                </Grid>)"
        };
        _root = Markup::XamlReader::Load(winrt::hstring{ markup }).as<Controls::Grid>();
        _root.FindName(L"Message").as<Controls::TextBlock>().Text(RS_(L"PoppedOutMessage"));

        _putBack = _root.FindName(L"PutBack").as<Controls::Button>();
        _putBack.Content(winrt::box_value(RS_(L"PoppedOutPutBack")));
        _putBack.Click([weak = get_weak()](auto&&, auto&&) {
            // Later: it takes this button away.
            if (const auto self{ weak.get() })
            {
                self->_root.Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak]() {
                    const auto place{ weak.get() };
                    if (const auto home{ place ? place->Home() : nullptr })
                    {
                        winrt::get_self<TerminalPage>(home)->PutPaneBack(*place, true);
                    }
                });
            }
        });

        const auto show = _root.FindName(L"Show").as<Controls::Button>();
        show.Content(winrt::box_value(RS_(L"PoppedOutShow")));
        show.Click([weak = get_weak()](auto&&, auto&&) {
            const auto self{ weak.get() };
            if (const auto window{ self ? self->Window() : nullptr })
            {
                winrt::get_self<TerminalPage>(window)->SummonWindowRequested.raise(nullptr, nullptr);
            }
        });
    }

    void PoppedOutPaneContent::Focus(const FocusState reason)
    {
        if (reason != FocusState::Unfocused)
        {
            _putBack.Focus(reason);
        }
    }

    // Method Description:
    // - The tab or the pane this keeps a place in was closed. That is where the
    //   program belongs, so it is closed too.
    void PoppedOutPaneContent::Close()
    {
        const auto program = _program;
        const auto window = _window.get();
        Leave();
        if (program && window)
        {
            winrt::get_self<TerminalPage>(window)->ClosePoppedOutPane(program);
        }
    }

    INewContentArgs PoppedOutPaneContent::GetNewTerminalArgs(const BuildStartupKind kind) const
    {
        return _program ? _program.GetNewTerminalArgs(kind) : nullptr;
    }

    winrt::Windows::UI::Xaml::Media::Brush PoppedOutPaneContent::BackgroundBrush()
    {
        return _root.Background();
    }
}
