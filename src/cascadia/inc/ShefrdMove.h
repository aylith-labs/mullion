// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Moving tabs into shefrd, the part that is plain text: the scripts that ask
// shefrd for its spaces, make the panes, and start each session in its pane,
// and reading back what they print.
//
// A running program cannot change terminals, so a move is: make an empty pane
// in shefrd, close the tab here, then start the same thing again over there.
// The three steps are three scripts, in that order, because an agent must have
// stopped before its conversation is opened a second time, and because nothing
// here may be closed until its new pane exists.
//
// Everything is UTF-8 and depends on nothing but the standard library, so the
// scripts can be tested without a Terminal. They run under `bash -ls`: a login
// shell, because shefrd usually lives in a directory only the user's profile
// adds to PATH. Whatever that profile prints is ignored; lines of ours start
// with '@'.

#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ShefrdMove
{
    struct Space
    {
        std::string Id;
        std::string Label;
    };

    // One pane to make. Directory may be a Windows path; the script converts it.
    struct Pane
    {
        std::string Directory;
    };

    // One shefrd tab to make, with its panes in order.
    struct Tab
    {
        std::string Label;
        std::vector<Pane> Panes;
    };

    // What to start in a pane once the tab it came from is closed.
    struct Launch
    {
        size_t Pane{ 0 }; // counted across all tabs, in order
        // Set for a Windows program: a full path, or a bare name such as
        // "claude" that is looked up as claude.exe first. In WSL the bare name
        // would find the Linux build, which has none of the conversations.
        std::string WindowsProgram;
        // The rest of the line, already quoted for a POSIX shell. The whole
        // line when WindowsProgram is empty.
        std::string Arguments;
        // A process inside WSL that has to be gone first, or 0.
        long WaitForPid{ 0 };
    };

    inline std::string Quote(std::string_view text)
    {
        std::string quoted{ '\'' };
        for (const auto ch : text)
        {
            if (ch == '\'')
            {
                quoted.append("'\\''");
            }
            else if (ch != '\0' && ch != '\r' && ch != '\n')
            {
                quoted.push_back(ch);
            }
        }
        quoted.push_back('\'');
        return quoted;
    }

    // Halving one pane over and over leaves slivers, so each split takes the
    // largest pane there is. Returns, for panes 1..count-1, which existing pane
    // to split and whether the new one goes to the right (else below).
    inline std::vector<std::pair<size_t, bool>> Splits(size_t count)
    {
        // A terminal is about twice as wide as it is tall on screen.
        std::vector<std::pair<double, double>> sizes{ { 2.0, 1.0 } };
        std::vector<std::pair<size_t, bool>> splits;
        for (size_t i = 1; i < count; ++i)
        {
            size_t largest = 0;
            for (size_t j = 1; j < sizes.size(); ++j)
            {
                if (sizes[j].first * sizes[j].second > sizes[largest].first * sizes[largest].second)
                {
                    largest = j;
                }
            }
            auto& [width, height] = sizes[largest];
            const auto right = width > height;
            (right ? width : height) /= 2;
            const auto half = sizes[largest];
            sizes.push_back(half);
            splits.emplace_back(largest, right);
        }
        return splits;
    }

    inline std::string Prologue(std::string_view shefrd)
    {
        std::string script{ "sf() { " };
        script.append(shefrd);
        // Not our stdin: that is the rest of this script.
        script.append(R"SH( "$@" </dev/null; }
field() { grep -o "\"$1\":\"[^\"]*\"" | head -1 | cut -d'"' -f4; }
)SH");
        return script;
    }

    inline std::string ListScript(std::string_view shefrd = "shefrd")
    {
        auto script = Prologue(shefrd);
        script.append(R"SH(command -v shefrd >/dev/null 2>&1 || { echo '@missing'; exit 0; }
out=$(sf workspace list 2>&1) || { echo "@error $(printf %s "$out" | tr '\n' ' ')"; exit 0; }
echo "@spaces $(printf %s "$out" | tr -d '\n')"
)SH");
        return script;
    }

    // Makes the panes and prints "@pane <n> <id>" for each. On any failure it
    // takes back what it made and prints "@error": panes it created are empty,
    // so closing them loses nothing.
    // An empty spaceId makes a new space called spaceLabel.
    inline std::string PrepareScript(std::string_view spaceId, std::string_view spaceLabel, const std::vector<Tab>& tabs, std::string_view shefrd = "shefrd")
    {
        auto script = Prologue(shefrd);
        script.append(R"SH(made=""; space=""; mine=""
undo() {
  if [ -n "$mine" ]; then sf workspace close "$space" >/dev/null 2>&1
  else for t in $made; do sf tab close "$t" >/dev/null 2>&1; done; fi
  echo "@error $(printf %s "$1" | tr '\n' ' ')"
  exit 0
}
dir() {
  case $1 in
    '') d=$HOME ;;
    [A-Za-z]:*|'\\'*) d=$(wslpath -u "$1" 2>/dev/null) ;;
    //*) d=$(wslpath -u "$(printf %s "$1" | tr / '\\')" 2>/dev/null) ;;
    *) d=$1 ;;
  esac
  [ -d "$d" ] || d=$HOME
  printf %s "$d"
}
)SH");
        script.append("space=").append(Quote(spaceId)).append("\n");

        size_t index = 0;
        auto first = true;
        for (const auto& tab : tabs)
        {
            if (tab.Panes.empty())
            {
                continue;
            }
            const auto directory = "\"$(dir " + Quote(tab.Panes[0].Directory) + ")\"";
            if (first && spaceId.empty())
            {
                script.append("out=$(sf workspace create --no-focus --label ").append(Quote(spaceLabel)).append(" --cwd ").append(directory).append(" 2>&1) || undo \"$out\"\n");
                script.append("space=$(printf %s \"$out\" | field workspace_id); mine=1\n");
                script.append("sf tab rename \"$(printf %s \"$out\" | field tab_id)\" ").append(Quote(tab.Label)).append(" >/dev/null 2>&1\n");
            }
            else
            {
                script.append("out=$(sf tab create --no-focus --workspace \"$space\" --label ").append(Quote(tab.Label)).append(" --cwd ").append(directory).append(" 2>&1) || undo \"$out\"\n");
                script.append("made=\"$made $(printf %s \"$out\" | field tab_id)\"\n");
            }
            first = false;

            const auto base = index;
            const auto store = [&](size_t at) {
                const auto name = "p" + std::to_string(at);
                script.append(name).append("=$(printf %s \"$out\" | field pane_id); [ -n \"$").append(name).append("\" ] || undo \"$out\"\n");
            };
            store(index++);
            const auto splits = Splits(tab.Panes.size());
            for (size_t i = 0; i < splits.size(); ++i)
            {
                script.append("out=$(sf pane split --no-focus --pane \"$p").append(std::to_string(base + splits[i].first)).append("\" --direction ").append(splits[i].second ? "right" : "down");
                script.append(" --cwd \"$(dir ").append(Quote(tab.Panes[i + 1].Directory)).append(")\" 2>&1) || undo \"$out\"\n");
                store(index++);
            }
        }

        // All or nothing: the caller closes tabs on the strength of these lines.
        for (size_t i = 0; i < index; ++i)
        {
            const auto number = std::to_string(i);
            script.append("echo \"@pane ").append(number).append(" $p").append(number).append("\"\n");
        }
        script.append("echo \"@space $space\"\necho @done\n");
        return script;
    }

    // Starts each session in its pane; prints "@ok <n>" or "@fail <n>".
    // paneIds is indexed by Launch::Pane.
    inline std::string LaunchScript(const std::vector<std::string>& paneIds, const std::vector<Launch>& launches, std::string_view shefrd = "shefrd")
    {
        auto script = Prologue(shefrd);
        script.append(R"SH(win() {
  case $1 in
    *[:\\]*) w=$(wslpath -u "$1" 2>/dev/null); [ -x "$w" ] || return 1; printf '%q' "$w" ;;
    *) if command -v "$1.exe" >/dev/null 2>&1; then printf %s "$1.exe"; else printf %s "cmd.exe /c $1"; fi ;;
  esac
}
start() {
  n=$1; pane=$2; pid=$3; program=$4; line=$5
  if [ "$pid" -gt 0 ]; then
    i=0
    while kill -0 "$pid" 2>/dev/null; do
      i=$((i+1)); [ $i -lt 50 ] || { echo "@fail $n"; return; }
      sleep 0.2
    done
  fi
  if [ -n "$program" ]; then
    w=$(win "$program") || { echo "@fail $n"; return; }
    line="$w${line:+ $line}"
  fi
  if sf pane run "$pane" "$line" >/dev/null 2>&1; then echo "@ok $n"; else echo "@fail $n"; fi
}
)SH");
        for (const auto& launch : launches)
        {
            if (launch.Pane >= paneIds.size() || (launch.WindowsProgram.empty() && launch.Arguments.empty()))
            {
                continue;
            }
            script.append("start ").append(std::to_string(launch.Pane)).append(" ").append(Quote(paneIds[launch.Pane]));
            script.append(" ").append(std::to_string(launch.WaitForPid)).append(" ").append(Quote(launch.WindowsProgram)).append(" ").append(Quote(launch.Arguments)).append("\n");
        }
        script.append("echo @done\n");
        return script;
    }

    struct Reply
    {
        bool Missing{ false }; // no shefrd in that distribution
        bool Done{ false };
        std::string Error;
        std::string SpacesJson;
        std::string SpaceId;
        std::vector<std::string> Panes; // by index
        std::vector<size_t> Started;
        std::vector<size_t> Failed;
    };

    inline Reply ParseReply(std::string_view output)
    {
        Reply reply;
        const auto number = [](std::string_view text) {
            size_t value = 0;
            for (const auto ch : text)
            {
                if (ch < '0' || ch > '9' || value > 10'000)
                {
                    break;
                }
                value = value * 10 + static_cast<size_t>(ch - '0');
            }
            return value;
        };

        while (!output.empty())
        {
            const auto end = output.find('\n');
            auto line = output.substr(0, end);
            output = end == std::string_view::npos ? std::string_view{} : output.substr(end + 1);
            if (!line.empty() && line.back() == '\r')
            {
                line.remove_suffix(1);
            }
            if (line.empty() || line.front() != '@')
            {
                continue;
            }
            const auto space = line.find(' ');
            const auto verb = line.substr(1, space == std::string_view::npos ? space : space - 1);
            const auto rest = space == std::string_view::npos ? std::string_view{} : line.substr(space + 1);

            if (verb == "missing")
            {
                reply.Missing = true;
            }
            else if (verb == "done")
            {
                reply.Done = true;
            }
            else if (verb == "error")
            {
                reply.Error = rest.empty() ? "unknown error" : std::string{ rest };
            }
            else if (verb == "spaces")
            {
                reply.SpacesJson = rest;
            }
            else if (verb == "space")
            {
                reply.SpaceId = rest;
            }
            else if (verb == "ok")
            {
                reply.Started.push_back(number(rest));
            }
            else if (verb == "fail")
            {
                reply.Failed.push_back(number(rest));
            }
            else if (verb == "pane")
            {
                const auto gap = rest.find(' ');
                const auto index = number(rest);
                if (gap != std::string_view::npos && index <= reply.Panes.size())
                {
                    reply.Panes.resize((std::max)(reply.Panes.size(), index + 1));
                    reply.Panes[index] = rest.substr(gap + 1);
                }
            }
        }
        return reply;
    }

    // A tab's title as a shefrd tab label: without the status mark an agent
    // puts in front of it, and short enough for a tab.
    inline std::string Label(std::string_view title, size_t limit = 40)
    {
        // Agents lead with a dingbat or a braille spinner frame, U+2580..U+2BFF,
        // which is E2 96..AF xx in UTF-8.
        while (title.size() >= 3 && static_cast<unsigned char>(title[0]) == 0xE2 &&
               static_cast<unsigned char>(title[1]) >= 0x96 && static_cast<unsigned char>(title[1]) <= 0xAF)
        {
            title.remove_prefix(3);
            while (!title.empty() && title.front() == ' ')
            {
                title.remove_prefix(1);
            }
        }
        if (title.size() > limit)
        {
            title = title.substr(0, limit);
            // Not in the middle of a character.
            while (!title.empty() && (static_cast<unsigned char>(title.back()) & 0xC0) == 0x80)
            {
                title.remove_suffix(1);
            }
            if (!title.empty() && static_cast<unsigned char>(title.back()) >= 0xC0)
            {
                title.remove_suffix(1);
            }
        }
        while (!title.empty() && title.back() == ' ')
        {
            title.remove_suffix(1);
        }
        return std::string{ title.empty() ? std::string_view{ "Mullion" } : title };
    }
}
