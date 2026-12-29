// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The screens agents drew for one draft each, 120 by 40, captured from the real programs on
// 2026-12-29. The same ones are in shefrd's src/prompt_box/screens.

#pragma once

#include <array>
#include <string_view>

struct PromptScreen
{
    std::wstring_view Agent;
    std::wstring_view Draft;
    std::wstring_view Screen;
};

// clang-format off
inline constexpr std::array PromptScreens{
    PromptScreen{ L"claude", L"empty", LR"~(
 ▐▛███▛█   Claude Code v2.1.358
▝▜██████▀  Opus 5.6 · API Usage Billing
 ▝▝   ▝▝   ~/w

▎ Auto mode is now Claude Code's default permission mode.
▎ Auto mode lets Claude handle permission prompts automatically. Claude checks each tool call for risky actions and
▎ prompt injection before executing, runs the ones it assesses as lower-risk, and blocks the rest.
▎ https://code.claude.com/docs/en/permission-modes



























────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
❯
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  ⏵⏵ auto mode on (shift+tab to cycle))~" },
    PromptScreen{ L"claude", L"lines", LR"~(
 ▐▛███▛█   Claude Code v2.1.358
▝▜██████▀  Opus 5.6 · API Usage Billing
 ▝▝   ▝▝   ~/w

▎ Auto mode is now Claude Code's default permission mode.
▎ Auto mode lets Claude handle permission prompts automatically. Claude checks each tool call for risky actions and
▎ prompt injection before executing, runs the ones it assesses as lower-risk, and blocks the rest.
▎ https://code.claude.com/docs/en/permission-modes


























                                                                                          ctrl+y to paste deleted text
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
❯ [Pasted text #1 +3 lines]
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  paste again to expand)~" },
    PromptScreen{ L"claude", L"long", LR"~(
 ▐▛███▛█   Claude Code v2.1.358
▝▜██████▀  Opus 5.6 · API Usage Billing
 ▝▝   ▝▝   ~/w

▎ Auto mode is now Claude Code's default permission mode.
▎ Auto mode lets Claude handle permission prompts automatically. Claude checks each tool call for risky actions and
▎ prompt injection before executing, runs the ones it assesses as lower-risk, and blocks the rest.
▎ https://code.claude.com/docs/en/permission-modes

























────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
❯ xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  ⏵⏵ auto mode on (shift+tab to cycle))~" },
    PromptScreen{ L"claude", L"paste", LR"~(
 ▐▛███▛█   Claude Code v2.1.358
▝▜██████▀  Opus 5.6 · API Usage Billing
 ▝▝   ▝▝   ~/w

▎ Auto mode is now Claude Code's default permission mode.
▎ Auto mode lets Claude handle permission prompts automatically. Claude checks each tool call for risky actions and
▎ prompt injection before executing, runs the ones it assesses as lower-risk, and blocks the rest.
▎ https://code.claude.com/docs/en/permission-modes



























────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
❯ see [Pasted text #1 +29 lines] tail
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  paste again to expand)~" },
    PromptScreen{ L"claude", L"tall", LR"~(
 ▐▛███▛█   Claude Code v2.1.358
▝▜██████▀  Opus 5.6 · API Usage Billing
 ▝▝   ▝▝   ~/w

▎ Auto mode is now Claude Code's default permission mode.
▎ Auto mode lets Claude handle permission prompts automatically. Claude checks each tool call for risky actions and
▎ prompt injection before executing, runs the ones it assesses as lower-risk, and blocks the rest.
▎ https://code.claude.com/docs/en/permission-modes













─── ↑ 6 more ───────────────────────────────────────────────────────────────────────────────────────────────────────────
  tall0075 tall0076 tall0077 tall0078 tall0079 tall0080 tall0081 tall0082 tall0083 tall0084 tall0085 tall0086 tall0087
  tall0088 tall0089 tall0090 tall0091 tall0092 tall0093 tall0094 tall0095 tall0096 tall0097 tall0098 tall0099
  tall0100 tall0101 tall0102 tall0103 tall0104 tall0105 tall0106 tall0107 tall0108 tall0109 tall0110 tall0111 tall0112
  tall0113 tall0114 tall0115 tall0116 tall0117 tall0118 tall0119 tall0120 tall0121 tall0122 tall0123 tall0124
  tall0125 tall0126 tall0127 tall0128 tall0129 tall0130 tall0131 tall0132 tall0133 tall0134 tall0135 tall0136 tall0137
  tall0138 tall0139 tall0140 tall0141 tall0142 tall0143 tall0144 tall0145 tall0146 tall0147 tall0148 tall0149
  tall0150 tall0151 tall0152 tall0153 tall0154 tall0155 tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162
  tall0163 tall0164 tall0165 tall0166 tall0167 tall0168 tall0169 tall0170 tall0171 tall0172 tall0173 tall0174
  tall0175 tall0176 tall0177 tall0178 tall0179 tall0180 tall0181 tall0182 tall0183 tall0184 tall0185 tall0186 tall0187
  tall0188 tall0189 tall0190 tall0191 tall0192 tall0193 tall0194 tall0195 tall0196 tall0197 tall0198 tall0199
  tall0200 tall0201 tall0202 tall0203 tall0204 tall0205 tall0206 tall0207 tall0208 tall0209 tall0210 tall0211 tall0212
  tall0213 tall0214 tall0215 tall0216 tall0217 tall0218 tall0219 tall0220 tall0221 tall0222 tall0223 tall0224
  tall0225 tall0226 tall0227 tall0228 tall0229 tall0230 tall0231 tall0232 tall0233 tall0234 tall0235 tall0236 tall0237
  tall0238 tall0239 tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246 tall0247 tall0248 tall0249
  tall0250 tall0251 tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  ⏵⏵ auto mode on (shift+tab to cycle))~" },
    PromptScreen{ L"claude", L"typed", LR"~(
 ▐▛███▛█   Claude Code v2.1.358
▝▜██████▀  Opus 5.6 · API Usage Billing
 ▝▝   ▝▝   ~/w

▎ Auto mode is now Claude Code's default permission mode.
▎ Auto mode lets Claude handle permission prompts automatically. Claude checks each tool call for risky actions and
▎ prompt injection before executing, runs the ones it assesses as lower-risk, and blocks the rest.
▎ https://code.claude.com/docs/en/permission-modes



























────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
❯ zebra draft
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  ⏵⏵ auto mode on (shift+tab to cycle))~" },
    PromptScreen{ L"claude", L"wrap", LR"~(
 ▐▛███▛█   Claude Code v2.1.358
▝▜██████▀  Opus 5.6 · API Usage Billing
 ▝▝   ▝▝   ~/w

▎ Auto mode is now Claude Code's default permission mode.
▎ Auto mode lets Claude handle permission prompts automatically. Claude checks each tool call for risky actions and
▎ prompt injection before executing, runs the ones it assesses as lower-risk, and blocks the rest.
▎ https://code.claude.com/docs/en/permission-modes
























────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
❯ zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012
  word013 word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026
  word027 word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040
  word041 word042 word043 word044
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  ⏵⏵ auto mode on (shift+tab to cycle))~" },
    PromptScreen{ L"cline", L"empty", LR"~(




                                                           @@
                                                         @@@@@@
                                                    @@@@@@@@@@@@@@@@
                                                  @@@@@@@@@@@@@@@@@@@@
                                                 @@@@@@@@@@@@@@@@@@@@@@
                                                 @@@@@    @@@@    @@@@@
                                               @@@@@@     *@@@     @@@@@@
                                               @@@@@@     *@@@     @@@@@@
                                                 @@@@@    @@@@.   @@@@@
                                                 @@@@@@@@@@@@@@@@@@@@@@
                                                  @@@@@@@@@@@@@@@@@@@@
                                                    @@@@@@@@@@@@@@@@.

                                                 What can I do for you?

                             Use / for slash commands, @ for file mentions, Ctrl+P for menu

                          ────────────────────────────────────────────────────────────────────
                          ❯ What can I do for you?
                          ────────────────────────────────────────────────────────────────────

                           Claude Opus 4.8 ██████ (0) $0.00                ○ Plan ● Act (Tab)
                           w
                           ▶▶ Auto-approve all enabled (Shift+Tab))~" },
    PromptScreen{ L"cline", L"lines", LR"~(



                                                        .
                                                      @@@@@
                                                      @@@@@@@@@@@
                                                #@@@@@@@@@@@@@@@@@@
                                              @@@@@@@@@@@@@@@@@@@@@@@
                                              @@@@@@@@@@@@@@@@@@@@@@@
                                              @@@@@@@@@@@@@@@@@@@@@@@
                                              @@@@@@:@@@@@@@@@@@@@@@@
                                              +@. @@#   @@@@@@@@@@@@
                                               @+ @@@. @@@@@@@@@@@@:
                                               @@@@@@@@@@@@@@@@@@
                                               *@@@@@@@@@@@@@@@@

                                                 What can I do for you?

                             Use / for slash commands, @ for file mentions, Ctrl+P for menu

                          ────────────────────────────────────────────────────────────────────
                          ❯ zebra one
                              indented two

                            four
                          ────────────────────────────────────────────────────────────────────

                           Claude Opus 4.8 ██████ (0) $0.00                ○ Plan ● Act (Tab)
                           w
                           ▶▶ Auto-approve all enabled (Shift+Tab))~" },
    PromptScreen{ L"cline", L"long", LR"~(


                                                           #@
                                                         *@@@@@
                                                    @@@@@@@@@@@@@@@@.
                                                  @@@@@@@@@@@@@@@@@@@@
                                                 @@@@@@@@@@@@@@@@@@@@@@@
                                                 @@@@@@@@@@@@@@@@@#@@@@@
                                               @@@@@@@@@@@@@@@@@@@@@@@@@@
                                               #@@@@@@     @@@     @@@@@@
                                                 @@@@@*   ;@@@@    @@@@@
                                                 @@@@@@@@@@@@@@@@@@@@@@@
                                                  @@@@@@@@@@@@@@@@@@@@@
                                                    @@@@@@@@@@@@@@@@@

                                                 What can I do for you?

                             Use / for slash commands, @ for file mentions, Ctrl+P for menu

                          ────────────────────────────────────────────────────────────────────
                          ❯ xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
                            xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
                            xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
                            xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
                            xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end
                          ────────────────────────────────────────────────────────────────────

                           Claude Opus 4.8 ██████ (0) $0.00                ○ Plan ● Act (Tab)
                           w
                           ▶▶ Auto-approve all enabled (Shift+Tab))~" },
    PromptScreen{ L"cline", L"paste", LR"~(




                                                         #
                                                       @@@@@
                                                     *#@@@@@@@@@@@.
                                                @@@@@@@@@@@@@@@@@@@@
                                              @@@@@@@@@@@@@@@@@@@@@@@@
                                              @@@@@@@@@@#@@@@@@@@@@@@@
                                              @@@@@@@@@@@@@@@@@@@@@@@@
                                              @@;:  @@.   @@@@@@@@@@@@
                                              ;@#   @@#   @@@@@@@@@@@
                                               @@# @@@@@;@@@@@@@@@@@#
                                               @@@@@@@@@@@@@@@@@@@@
                                               ;@@@@@@@@@@@@@@@##

                                                 What can I do for you?

                             Use / for slash commands, @ for file mentions, Ctrl+P for menu

                          ────────────────────────────────────────────────────────────────────
                          ❯ see [zebra line 0 zebra line 1 zebra line 2 zebra lin... Pasted
                            +30 lines] tail
                          ────────────────────────────────────────────────────────────────────

                           Claude Opus 4.8 ██████ (0) $0.00                ○ Plan ● Act (Tab)
                           w
                           ▶▶ Auto-approve all enabled (Shift+Tab))~" },
    PromptScreen{ L"cline", L"tall", LR"~(


                                                             +;
                                                           @@@@@@
                                                     @@@@@@@@@@@@#+
                                                   @@@@@@@@@@@@@@@@@@@@
                                                  @@@@@@@@@@@@@@@@@@@@@@@
                                                 #@@@@@@@@@@@@@@#@@@@@@@@
                                                 @@@@@@@@@@@@@@@@@@@@@@@@
                                                 @@@@@@@@@@@@    #@@   #@
                                                  *@@@@@@@@@@@   @@@   @@
                                                   @@@@@@@@@@@@@@@@@@@@@@
                                                     @@@@@@@@@@@@@@@@@@@@
                                                       +###@@@@@@@@@@@@@

                                                 What can I do for you?

                             Use / for slash commands, @ for file mentions, Ctrl+P for menu

                          ────────────────────────────────────────────────────────────────────
                          ❯ tall0225 tall0226 tall0227 tall0228 tall0229 tall0230 tall0231
                            tall0232 tall0233 tall0234 tall0235 tall0236 tall0237 tall0238
                            tall0239 tall0240 tall0241 tall0242 tall0243 tall0244 tall0245
                            tall0246 tall0247 tall0248 tall0249 tall0250 tall0251 tall0252
                            tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259
                          ────────────────────────────────────────────────────────────────────

                           Claude Opus 4.8 ██████ (0) $0.00                ○ Plan ● Act (Tab)
                           w
                           ▶▶ Auto-approve all enabled (Shift+Tab))~" },
    PromptScreen{ L"cline", L"typed", LR"~(




                                                        :+
                                                      @@@@@@
                                                     :#@@@@@@@@@@@
                                                @@@@@@@@@@@@@@@@@@@@
                                              @@@@@@@@@@@@@@@@@@@@@@@:
                                              @@@@@@@@@@@@@@@@@@@@@@@@
                                              @@@@@@@@@@@@@@@@@@@@@@@@
                                              @@@@+@@*   @@@@@@@@@@@@@
                                              *@   @@#   @@@@@@@@@@@@
                                               @@. @@@# @@@@@@@@@@@@
                                               @@@@@@@@@@@@@@@@@@@
                                               #@@@@@@@@@@@@@@@#:

                                                 What can I do for you?

                             Use / for slash commands, @ for file mentions, Ctrl+P for menu

                          ────────────────────────────────────────────────────────────────────
                          ❯ zebra draft
                          ────────────────────────────────────────────────────────────────────

                           Claude Opus 4.8 ██████ (0) $0.00                ○ Plan ● Act (Tab)
                           w
                           ▶▶ Auto-approve all enabled (Shift+Tab))~" },
    PromptScreen{ L"cline", L"wrap", LR"~(


                                                            @#
                                                          @@@@@@
                                                    *@@@@@@@@@@@@@@@*
                                                  :@@@@@@@@@@@@@@@@@@@@
                                                 @#@@@@@@@@@@@@@@@@@@@@@@
                                                 @@@@@@@@@@@@@@@@@@@@@@@@
                                                @@@@@@@@@@@@@@@@@@@@@@@@@
                                                @@@@@@@@@     @@@    #@@@
                                                 @@@@@@@@    @@@@    @@@@
                                                  #@@@@@@@@@@@@@@@@@@@@@@
                                                   ##@@@@@@@@@@@@@@@@@@@
                                                      #@@@@@@@@@@@@@@@@

                                                 What can I do for you?

                             Use / for slash commands, @ for file mentions, Ctrl+P for menu

                          ────────────────────────────────────────────────────────────────────
                          ❯ word007 word008 word009 word010 word011 word012 word013 word014
                            word015 word016 word017 word018 word019 word020 word021 word022
                            word023 word024 word025 word026 word027 word028 word029 word030
                            word031 word032 word033 word034 word035 word036 word037 word038
                            word039 word040 word041 word042 word043 word044
                          ────────────────────────────────────────────────────────────────────

                           Claude Opus 4.8 ██████ (0) $0.00                ○ Plan ● Act (Tab)
                           w
                           ▶▶ Auto-approve all enabled (Shift+Tab))~" },
    PromptScreen{ L"codex", L"empty", LR"~(
  >_ OpenAI Codex (v0.180.0)
     ~/w








                                                       ⣀⣤⣤⣤⣀⣀
                                                    ⣠⣶⣿⣿⣿⣿⣿⣿⣿⣿⣦⣤⣤⣤⣤⣤⣤⡀
                                                  ⢀⣾⣿⣿⠿⠋⠉⠉⢉⣭⣿⣿⣿⣿⣿⠿⣿⣿⣿⣿⣷⣄
                                                 ⣀⣾⣿⣿⠃ ⣀⣴⣾⣿⣿⡿⠟⠋ ⣀⡀ ⠈⠙⢿⣿⣿⣧
                                              ⣀⣶⣿⣿⣿⣿⡇ ⢸⣿⣿⡿⠛⠉⢀⣠⣴⣿⣿⣿⣷⣦⣀⠈⢻⣿⣿⡇
                                             ⣰⣿⣿⡿⢿⣿⣿⡇ ⢸⣿⣿⢀⣤⣶⣿⣿⣿⠟⠛⠻⣿⣿⣿⣿⣮⣿⣿⡷
                                            ⢰⣿⣿⡟⠁⢸⣿⣿⡇ ⢸⣿⣿⣿⣿⠿⠿⣿⣿⣿⣦⣄⡀⠈⠛⠿⣿⣿⣿⣧⡀
                                            ⣾⣿⣿⠃ ⢸⣿⣿⡇ ⢸⣿⣿⠋⠁  ⠈⠙⢻⣿⣿⣿⣶⣤⡀ ⠹⢿⣿⣷⡄
                                            ⢸⣿⣿⣇ ⠸⣿⣿⣷⣦⣼⣿⣿      ⢸⣿⣿⠻⢿⣿⣿⡇ ⠘⣿⣿⣿
                                            ⠈⢿⣿⣿⣦⡀⠈⠛⠿⣿⣿⣿⣿⣄⡀  ⢀⣠⣼⣿⣿  ⣿⣿⡇  ⣿⣿⣿⠇
                                              ⢻⣿⣿⣿⣷⣦⣀⠈⠙⠻⣿⣿⣿⣶⣶⣿⣿⣿⣿⣿  ⣿⣿⡇ ⣠⣿⣿⣿
                                              ⢸⣿⣿⡿⢿⣿⣿⣿⣦⣠⣴⣿⣿⣿⡿⠟⠋⢸⣿⣿  ⣿⣿⣷⣴⣿⣿⣿⠃
                                              ⠘⣿⣿⣷ ⠈⠛⢿⣿⣿⣿⠿⠋⠉ ⣠⣴⣿⣿⣿  ⣿⣿⣿⣿⣿⠟⠁
                                               ⠻⣿⣿⣿⣤⣀ ⠈⠉ ⢀⣤⣶⣿⣿⣿⠿⠟⠁ ⣰⣿⣿⡟⠋⠁
                                                ⠈⠿⣿⣿⣿⣿⣶⣾⣿⣿⣿⣿⠟⠋⠁  ⣠⣼⣿⣿⡟
                                                   ⠙⠛⠛⠛⠻⠛⢿⣿⣿⣿⣿⣷⣾⣿⣿⣿⡿⠏
                                                          ⠈⠙⠛⠿⠿⠿⠿⠛⠉







    ⠈                    ⢀  ⠈   ⠁                ⠐                        ⢀           ⠄⠈   ⠠            ⠈⡀        ⠁
›⠁Ask Codex to do anything   ⠈     ⠈    ⠁ ⠁                           ⠄    ⠂         ⠐
                                                    ⠠ ⠄⠂                   ⠈   ⠄                     ⠁⢀
  GPT-6.3 Astra default · ~/w
  ← for agents · ? for shortcuts)~" },
    PromptScreen{ L"codex", L"lines", LR"~(
  >_ OpenAI Codex (v0.180.0)
     ~/w








                                                       ⣀⣤⣤⣤⣀⣀
                                                    ⣠⣶⣿⣿⣿⣿⣿⣿⣿⣿⣦⣤⣤⣤⣤⣤⣤⡀
                                                  ⢀⣾⣿⣿⠿⠋⠉⠉⢉⣭⣿⣿⣿⣿⣿⠿⣿⣿⣿⣿⣷⣄
                                                 ⣀⣾⣿⣿⠃ ⣀⣴⣾⣿⣿⡿⠟⠋ ⣀⡀ ⠈⠙⢿⣿⣿⣧
                                              ⣀⣶⣿⣿⣿⣿⡇ ⢸⣿⣿⡿⠛⠉⢀⣠⣴⣿⣿⣿⣷⣦⣀⠈⢻⣿⣿⡇
                                             ⣰⣿⣿⡿⢿⣿⣿⡇ ⢸⣿⣿⢀⣤⣶⣿⣿⣿⠟⠛⠻⣿⣿⣿⣿⣮⣿⣿⡷
                                            ⢰⣿⣿⡟⠁⢸⣿⣿⡇ ⢸⣿⣿⣿⣿⠿⠿⣿⣿⣿⣦⣄⡀⠈⠛⠿⣿⣿⣿⣧⡀
                                            ⣾⣿⣿⠃ ⢸⣿⣿⡇ ⢸⣿⣿⠋⠁  ⠈⠙⢻⣿⣿⣿⣶⣤⡀ ⠹⢿⣿⣷⡄
                                            ⢸⣿⣿⣇ ⠸⣿⣿⣷⣦⣼⣿⣿      ⢸⣿⣿⠻⢿⣿⣿⡇ ⠘⣿⣿⣿
                                            ⠈⢿⣿⣿⣦⡀⠈⠛⠿⣿⣿⣿⣿⣄⡀  ⢀⣠⣼⣿⣿  ⣿⣿⡇  ⣿⣿⣿⠇
                                              ⢻⣿⣿⣿⣷⣦⣀⠈⠙⠻⣿⣿⣿⣶⣶⣿⣿⣿⣿⣿  ⣿⣿⡇ ⣠⣿⣿⣿
                                              ⢸⣿⣿⡿⢿⣿⣿⣿⣦⣠⣴⣿⣿⣿⡿⠟⠋⢸⣿⣿  ⣿⣿⣷⣴⣿⣿⣿⠃
                                              ⠘⣿⣿⣷ ⠈⠛⢿⣿⣿⣿⠿⠋⠉ ⣠⣴⣿⣿⣿  ⣿⣿⣿⣿⣿⠟⠁
                                               ⠻⣿⣿⣿⣤⣀ ⠈⠉ ⢀⣤⣶⣿⣿⣿⠿⠟⠁ ⣰⣿⣿⡟⠋⠁
                                                ⠈⠿⣿⣿⣿⣿⣶⣾⣿⣿⣿⣿⠟⠋⠁  ⣠⣼⣿⣿⡟
                                                   ⠙⠛⠛⠛⠻⠛⢿⣿⣿⣿⣿⣷⣾⣿⣿⣿⡿⠏
                                                          ⠈⠙⠛⠿⠿⠿⠿⠛⠉





› zebra one
    indented two

  four

  GPT-6.3 Astra default · ~/w)~" },
    PromptScreen{ L"codex", L"long", LR"~(
  >_ OpenAI Codex (v0.180.0)
     ~/w








                                                       ⣀⣤⣤⣤⣀⣀
                                                    ⣠⣶⣿⣿⣿⣿⣿⣿⣿⣿⣦⣤⣤⣤⣤⣤⣤⡀
                                                  ⢀⣾⣿⣿⠿⠋⠉⠉⢉⣭⣿⣿⣿⣿⣿⠿⣿⣿⣿⣿⣷⣄
                                                 ⣀⣾⣿⣿⠃ ⣀⣴⣾⣿⣿⡿⠟⠋ ⣀⡀ ⠈⠙⢿⣿⣿⣧
                                              ⣀⣶⣿⣿⣿⣿⡇ ⢸⣿⣿⡿⠛⠉⢀⣠⣴⣿⣿⣿⣷⣦⣀⠈⢻⣿⣿⡇
                                             ⣰⣿⣿⡿⢿⣿⣿⡇ ⢸⣿⣿⢀⣤⣶⣿⣿⣿⠟⠛⠻⣿⣿⣿⣿⣮⣿⣿⡷
                                            ⢰⣿⣿⡟⠁⢸⣿⣿⡇ ⢸⣿⣿⣿⣿⠿⠿⣿⣿⣿⣦⣄⡀⠈⠛⠿⣿⣿⣿⣧⡀
                                            ⣾⣿⣿⠃ ⢸⣿⣿⡇ ⢸⣿⣿⠋⠁  ⠈⠙⢻⣿⣿⣿⣶⣤⡀ ⠹⢿⣿⣷⡄
                                            ⢸⣿⣿⣇ ⠸⣿⣿⣷⣦⣼⣿⣿      ⢸⣿⣿⠻⢿⣿⣿⡇ ⠘⣿⣿⣿
                                            ⠈⢿⣿⣿⣦⡀⠈⠛⠿⣿⣿⣿⣿⣄⡀  ⢀⣠⣼⣿⣿  ⣿⣿⡇  ⣿⣿⣿⠇
                                              ⢻⣿⣿⣿⣷⣦⣀⠈⠙⠻⣿⣿⣿⣶⣶⣿⣿⣿⣿⣿  ⣿⣿⡇ ⣠⣿⣿⣿
                                              ⢸⣿⣿⡿⢿⣿⣿⣿⣦⣠⣴⣿⣿⣿⡿⠟⠋⢸⣿⣿  ⣿⣿⣷⣴⣿⣿⣿⠃
                                              ⠘⣿⣿⣷ ⠈⠛⢿⣿⣿⣿⠿⠋⠉ ⣠⣴⣿⣿⣿  ⣿⣿⣿⣿⣿⠟⠁
                                               ⠻⣿⣿⣿⣤⣀ ⠈⠉ ⢀⣤⣶⣿⣿⣿⠿⠟⠁ ⣰⣿⣿⡟⠋⠁
                                                ⠈⠿⣿⣿⣿⣿⣶⣾⣿⣿⣿⣿⠟⠋⠁  ⣠⣼⣿⣿⡟
                                                   ⠙⠛⠛⠛⠻⠛⢿⣿⣿⣿⣿⣷⣾⣿⣿⣿⡿⠏
                                                          ⠈⠙⠛⠿⠿⠿⠿⠛⠉






› xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end

  GPT-6.3 Astra default · ~/w)~" },
    PromptScreen{ L"codex", L"paste", LR"~(
  >_ OpenAI Codex (v0.180.0)
     ~/w












› zebra line 6                                                                                                         ↑
  zebra line 7
  zebra line 8
  zebra line 9
  zebra line 10
  zebra line 11
  zebra line 12
  zebra line 13
  zebra line 14
  zebra line 15
  zebra line 16
  zebra line 17
  zebra line 18
  zebra line 19
  zebra line 20
  zebra line 21
  zebra line 22
  zebra line 23
  zebra line 24
  zebra line 25
  zebra line 26
  zebra line 27
  zebra line 28
  zebra line 29 tail)~" },
    PromptScreen{ L"codex", L"tall", LR"~(
  >_ OpenAI Codex (v0.180.0)
     ~/w













› tall0000 tall0001 tall0002 tall0003 tall0004 tall0005 tall0006 tall0007 tall0008 tall0009 tall0010 tall0011 tall0012
  tall0013 tall0014 tall0015 tall0016 tall0017 tall0018 tall0019 tall0020 tall0021 tall0022 tall0023 tall0024 tall0025
  tall0026 tall0027 tall0028 tall0029 tall0030 tall0031 tall0032 tall0033 tall0034 tall0035 tall0036 tall0037 tall0038
  tall0039 tall0040 tall0041 tall0042 tall0043 tall0044 tall0045 tall0046 tall0047 tall0048 tall0049 tall0050 tall0051
  tall0052 tall0053 tall0054 tall0055 tall0056 tall0057 tall0058 tall0059 tall0060 tall0061 tall0062 tall0063 tall0064
  tall0065 tall0066 tall0067 tall0068 tall0069 tall0070 tall0071 tall0072 tall0073 tall0074 tall0075 tall0076 tall0077
  tall0078 tall0079 tall0080 tall0081 tall0082 tall0083 tall0084 tall0085 tall0086 tall0087 tall0088 tall0089 tall0090
  tall0091 tall0092 tall0093 tall0094 tall0095 tall0096 tall0097 tall0098 tall0099 tall0100 tall0101 tall0102 tall0103
  tall0104 tall0105 tall0106 tall0107 tall0108 tall0109 tall0110 tall0111 tall0112 tall0113 tall0114 tall0115 tall0116
  tall0117 tall0118 tall0119 tall0120 tall0121 tall0122 tall0123 tall0124 tall0125 tall0126 tall0127 tall0128 tall0129
  tall0130 tall0131 tall0132 tall0133 tall0134 tall0135 tall0136 tall0137 tall0138 tall0139 tall0140 tall0141 tall0142
  tall0143 tall0144 tall0145 tall0146 tall0147 tall0148 tall0149 tall0150 tall0151 tall0152 tall0153 tall0154 tall0155
  tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162 tall0163 tall0164 tall0165 tall0166 tall0167 tall0168
  tall0169 tall0170 tall0171 tall0172 tall0173 tall0174 tall0175 tall0176 tall0177 tall0178 tall0179 tall0180 tall0181
  tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188 tall0189 tall0190 tall0191 tall0192 tall0193 tall0194
  tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203 tall0204 tall0205 tall0206 tall0207
  tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215 tall0216 tall0217 tall0218 tall0219 tall0220
  tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227 tall0228 tall0229 tall0230 tall0231 tall0232 tall0233
  tall0234 tall0235 tall0236 tall0237 tall0238 tall0239 tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246
  tall0247 tall0248 tall0249 tall0250 tall0251 tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259


  GPT-6.3 Astra default · ~/w)~" },
    PromptScreen{ L"codex", L"typed", LR"~(
  >_ OpenAI Codex (v0.180.0)
     ~/w








                                                       ⣀⣤⣤⣤⣀⣀
                                                    ⣠⣶⣿⣿⣿⣿⣿⣿⣿⣿⣦⣤⣤⣤⣤⣤⣤⡀
                                                  ⢀⣾⣿⣿⠿⠋⠉⠉⢉⣭⣿⣿⣿⣿⣿⠿⣿⣿⣿⣿⣷⣄
                                                 ⣀⣾⣿⣿⠃ ⣀⣴⣾⣿⣿⡿⠟⠋ ⣀⡀ ⠈⠙⢿⣿⣿⣧
                                              ⣀⣶⣿⣿⣿⣿⡇ ⢸⣿⣿⡿⠛⠉⢀⣠⣴⣿⣿⣿⣷⣦⣀⠈⢻⣿⣿⡇
                                             ⣰⣿⣿⡿⢿⣿⣿⡇ ⢸⣿⣿⢀⣤⣶⣿⣿⣿⠟⠛⠻⣿⣿⣿⣿⣮⣿⣿⡷
                                            ⢰⣿⣿⡟⠁⢸⣿⣿⡇ ⢸⣿⣿⣿⣿⠿⠿⣿⣿⣿⣦⣄⡀⠈⠛⠿⣿⣿⣿⣧⡀
                                            ⣾⣿⣿⠃ ⢸⣿⣿⡇ ⢸⣿⣿⠋⠁  ⠈⠙⢻⣿⣿⣿⣶⣤⡀ ⠹⢿⣿⣷⡄
                                            ⢸⣿⣿⣇ ⠸⣿⣿⣷⣦⣼⣿⣿      ⢸⣿⣿⠻⢿⣿⣿⡇ ⠘⣿⣿⣿
                                            ⠈⢿⣿⣿⣦⡀⠈⠛⠿⣿⣿⣿⣿⣄⡀  ⢀⣠⣼⣿⣿  ⣿⣿⡇  ⣿⣿⣿⠇
                                              ⢻⣿⣿⣿⣷⣦⣀⠈⠙⠻⣿⣿⣿⣶⣶⣿⣿⣿⣿⣿  ⣿⣿⡇ ⣠⣿⣿⣿
                                              ⢸⣿⣿⡿⢿⣿⣿⣿⣦⣠⣴⣿⣿⣿⡿⠟⠋⢸⣿⣿  ⣿⣿⣷⣴⣿⣿⣿⠃
                                              ⠘⣿⣿⣷ ⠈⠛⢿⣿⣿⣿⠿⠋⠉ ⣠⣴⣿⣿⣿  ⣿⣿⣿⣿⣿⠟⠁
                                               ⠻⣿⣿⣿⣤⣀ ⠈⠉ ⢀⣤⣶⣿⣿⣿⠿⠟⠁ ⣰⣿⣿⡟⠋⠁
                                                ⠈⠿⣿⣿⣿⣿⣶⣾⣿⣿⣿⣿⠟⠋⠁  ⣠⣼⣿⣿⡟
                                                   ⠙⠛⠛⠛⠻⠛⢿⣿⣿⣿⣿⣷⣾⣿⣿⣿⡿⠏
                                                          ⠈⠙⠛⠿⠿⠿⠿⠛⠉








› zebra draft

  GPT-6.3 Astra default · ~/w)~" },
    PromptScreen{ L"codex", L"wrap", LR"~(
  >_ OpenAI Codex (v0.180.0)
     ~/w








                                                       ⣀⣤⣤⣤⣀⣀
                                                    ⣠⣶⣿⣿⣿⣿⣿⣿⣿⣿⣦⣤⣤⣤⣤⣤⣤⡀
                                                  ⢀⣾⣿⣿⠿⠋⠉⠉⢉⣭⣿⣿⣿⣿⣿⠿⣿⣿⣿⣿⣷⣄
                                                 ⣀⣾⣿⣿⠃ ⣀⣴⣾⣿⣿⡿⠟⠋ ⣀⡀ ⠈⠙⢿⣿⣿⣧
                                              ⣀⣶⣿⣿⣿⣿⡇ ⢸⣿⣿⡿⠛⠉⢀⣠⣴⣿⣿⣿⣷⣦⣀⠈⢻⣿⣿⡇
                                             ⣰⣿⣿⡿⢿⣿⣿⡇ ⢸⣿⣿⢀⣤⣶⣿⣿⣿⠟⠛⠻⣿⣿⣿⣿⣮⣿⣿⡷
                                            ⢰⣿⣿⡟⠁⢸⣿⣿⡇ ⢸⣿⣿⣿⣿⠿⠿⣿⣿⣿⣦⣄⡀⠈⠛⠿⣿⣿⣿⣧⡀
                                            ⣾⣿⣿⠃ ⢸⣿⣿⡇ ⢸⣿⣿⠋⠁  ⠈⠙⢻⣿⣿⣿⣶⣤⡀ ⠹⢿⣿⣷⡄
                                            ⢸⣿⣿⣇ ⠸⣿⣿⣷⣦⣼⣿⣿      ⢸⣿⣿⠻⢿⣿⣿⡇ ⠘⣿⣿⣿
                                            ⠈⢿⣿⣿⣦⡀⠈⠛⠿⣿⣿⣿⣿⣄⡀  ⢀⣠⣼⣿⣿  ⣿⣿⡇  ⣿⣿⣿⠇
                                              ⢻⣿⣿⣿⣷⣦⣀⠈⠙⠻⣿⣿⣿⣶⣶⣿⣿⣿⣿⣿  ⣿⣿⡇ ⣠⣿⣿⣿
                                              ⢸⣿⣿⡿⢿⣿⣿⣿⣦⣠⣴⣿⣿⣿⡿⠟⠋⢸⣿⣿  ⣿⣿⣷⣴⣿⣿⣿⠃
                                              ⠘⣿⣿⣷ ⠈⠛⢿⣿⣿⣿⠿⠋⠉ ⣠⣴⣿⣿⣿  ⣿⣿⣿⣿⣿⠟⠁
                                               ⠻⣿⣿⣿⣤⣀ ⠈⠉ ⢀⣤⣶⣿⣿⣿⠿⠟⠁ ⣰⣿⣿⡟⠋⠁
                                                ⠈⠿⣿⣿⣿⣿⣶⣾⣿⣿⣿⣿⠟⠋⠁  ⣠⣼⣿⣿⡟
                                                   ⠙⠛⠛⠛⠻⠛⢿⣿⣿⣿⣿⣷⣾⣿⣿⣿⡿⠏
                                                          ⠈⠙⠛⠿⠿⠿⠿⠛⠉





› zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012 word013
  word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026 word027
  word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040 word041
  word042 word043 word044

  GPT-6.3 Astra default · ~/w)~" },
    PromptScreen{ L"copilot", L"empty", LR"~(  Current   Sessions   Issues   Pull requests   Gists

╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
│                                                                                                                    │
│  ╭─╮╭─╮                             │  Getting started                                                             │
│  ╰─╯╰─╯  Copilot v1.0.129 uses AI.  │  Use the tabs above to explore your sessions and pull requests               │
│  █ ▘▝ █  Check for mistakes.        │  /init — Initialize Copilot instructions for this repository                 │
│   ▔▔▔▔                              │                                                                              │
│                                                                                                                    │
╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ● No Copilot instructions found for this repository. Run /init to generate them.

 ! Model "gpt-5" works best with wireApi: "responses". Set COPILOT_PROVIDER_WIRE_API=responses to enable full model
   capabilities.

 ! Model "gpt-5" is not in the built-in catalog. Using defaults for: prompt tokens
   (COPILOT_PROVIDER_MAX_PROMPT_TOKENS), output tokens (COPILOT_PROVIDER_MAX_OUTPUT_TOKENS). Run  copilot help
   providers  for configuration details.

 ! Model catalog ownership cannot be verified for the active credentials; omitting model ID completions

 ● MCP Servers reloaded: 1 server connected












 ~/w [⎇ main]                                                           Run on: This computer ctrl+e change environment
╻▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
┃
╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 ← open sidebar · Interactive · Manual Approval · / commands · ? help · tab next tab                              gpt-5)~" },
    PromptScreen{ L"copilot", L"lines", LR"~(  Current   Sessions   Issues   Pull requests   Gists

╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
│                                                                                                                    │
│  ╭──╮╭╮                             │  Getting started                                                             │
│  ╰──╯╰╯  Copilot v1.0.129 uses AI.  │  Use the tabs above to explore your sessions and pull requests               │
│  ██ ▘▝▐  Check for mistakes.        │  /init — Initialize Copilot instructions for this repository                 │
│    ▔▔▔                              │                                                                              │
│                                                                                                                    │
╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ● No Copilot instructions found for this repository. Run /init to generate them.

 ! Model "gpt-5" works best with wireApi: "responses". Set COPILOT_PROVIDER_WIRE_API=responses to enable full model
   capabilities.

 ! Model "gpt-5" is not in the built-in catalog. Using defaults for: prompt tokens
   (COPILOT_PROVIDER_MAX_PROMPT_TOKENS), output tokens (COPILOT_PROVIDER_MAX_OUTPUT_TOKENS). Run  copilot help
   providers  for configuration details.

 ! Model catalog ownership cannot be verified for the active credentials; omitting model ID completions

 ● MCP Servers reloaded: 1 server connected









 ~/w [⎇ main]                                                           Run on: This computer ctrl+e change environment
╻▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
┃ zebra one
┃   indented two
┃
┃ four
╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 Interactive · Manual Approval · @ files/sessions · # issues                                                      gpt-5)~" },
    PromptScreen{ L"copilot", L"long", LR"~(  Current   Sessions   Issues   Pull requests   Gists

╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
│                                                                                                                    │
│  ╭─╮╭─╮                             │  Getting started                                                             │
│  ╰─╯╰─╯  Copilot v1.0.129 uses AI.  │  Use the tabs above to explore your sessions and pull requests               │
│  █ ▘▝ █  Check for mistakes.        │  /init — Initialize Copilot instructions for this repository                 │
│   ▔▔▔▔                              │                                                                              │
│                                                                                                                    │
╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ● No Copilot instructions found for this repository. Run /init to generate them.

 ! Model "gpt-5" works best with wireApi: "responses". Set COPILOT_PROVIDER_WIRE_API=responses to enable full model
   capabilities.

 ! Model "gpt-5" is not in the built-in catalog. Using defaults for: prompt tokens
   (COPILOT_PROVIDER_MAX_PROMPT_TOKENS), output tokens (COPILOT_PROVIDER_MAX_OUTPUT_TOKENS). Run  copilot help
   providers  for configuration details.

 ! Model catalog ownership cannot be verified for the active credentials; omitting model ID completions

 ● MCP Servers reloaded: 1 server connected










 ~/w [⎇ main]                                                           Run on: This computer ctrl+e change environment
╻▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
┃ xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
┃ xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
┃ xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end
╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 Interactive · Manual Approval · @ files/sessions · # issues                                                      gpt-5)~" },
    PromptScreen{ L"copilot", L"paste", LR"~(  Current   Sessions   Issues   Pull requests   Gists

╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
│                                                                                                                    │
│  ╭─╮╭─╮                             │  Getting started                                                             │
│  ╰─╯╰─╯  Copilot v1.0.129 uses AI.  │  Use the tabs above to explore your sessions and pull requests               │
│  █ ▘▝ █  Check for mistakes.        │  /init — Initialize Copilot instructions for this repository                 │
│   ▔▔▔▔                              │                                                                              │
│                                                                                                                    │
╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ● No Copilot instructions found for this repository. Run /init to generate them.

 ! Model "gpt-5" is not in the built-in catalog. Using defaults for: prompt tokens
   (COPILOT_PROVIDER_MAX_PROMPT_TOKENS), output tokens (COPILOT_PROVIDER_MAX_OUTPUT_TOKENS). Run  copilot help
   providers  for configuration details.

 ! Model "gpt-5" works best with wireApi: "responses". Set COPILOT_PROVIDER_WIRE_API=responses to enable full model
   capabilities.

 ! Model catalog ownership cannot be verified for the active credentials; omitting model ID completions

 ● MCP Servers reloaded: 1 server connected












 ~/w [⎇ main]                                                           Run on: This computer ctrl+e change environment
╻▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
┃ see [Paste #1 - 30 lines] tail
╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 Interactive · Manual Approval · @ files/sessions · # issues                                                      gpt-5)~" },
    PromptScreen{ L"copilot", L"tall", LR"~(  Current   Sessions   Issues   Pull requests   Gists

│                                                                                                                    │ ┃
╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯ ┃
                                                                                                                       ┃
 ● No Copilot instructions found for this repository. Run /init to generate them.                                      ┃
                                                                                                                       ┃
 ! Model "gpt-5" works best with wireApi: "responses". Set COPILOT_PROVIDER_WIRE_API=responses to enable full model    ┃
   capabilities.                                                                                                       ┃
                                                                                                                       ┃
 ! Model "gpt-5" is not in the built-in catalog. Using defaults for: prompt tokens                                     ┃
   (COPILOT_PROVIDER_MAX_PROMPT_TOKENS), output tokens (COPILOT_PROVIDER_MAX_OUTPUT_TOKENS). Run  copilot help         ┃
   providers  for configuration details.                                                                               ┃
                                                                                                                       ┃
 ! Model catalog ownership cannot be verified for the active credentials; omitting model ID completions                ┃
                                                                                                                       ┃
 ● MCP Servers reloaded: 1 server connected                                                                            ┃
                                                                                                                       ┃
 ~/w [⎇ main]                                                           Run on: This computer ctrl+e change environment
╻▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
┃ tall0039 tall0040 tall0041 tall0042 tall0043 tall0044 tall0045 tall0046 tall0047 tall0048 tall0049 tall0050 tall0051
┃ tall0052 tall0053 tall0054 tall0055 tall0056 tall0057 tall0058 tall0059 tall0060 tall0061 tall0062 tall0063 tall0064
┃ tall0065 tall0066 tall0067 tall0068 tall0069 tall0070 tall0071 tall0072 tall0073 tall0074 tall0075 tall0076 tall0077
┃ tall0078 tall0079 tall0080 tall0081 tall0082 tall0083 tall0084 tall0085 tall0086 tall0087 tall0088 tall0089 tall0090
┃ tall0091 tall0092 tall0093 tall0094 tall0095 tall0096 tall0097 tall0098 tall0099 tall0100 tall0101 tall0102 tall0103
┃ tall0104 tall0105 tall0106 tall0107 tall0108 tall0109 tall0110 tall0111 tall0112 tall0113 tall0114 tall0115 tall0116
┃ tall0117 tall0118 tall0119 tall0120 tall0121 tall0122 tall0123 tall0124 tall0125 tall0126 tall0127 tall0128 tall0129
┃ tall0130 tall0131 tall0132 tall0133 tall0134 tall0135 tall0136 tall0137 tall0138 tall0139 tall0140 tall0141 tall0142
┃ tall0143 tall0144 tall0145 tall0146 tall0147 tall0148 tall0149 tall0150 tall0151 tall0152 tall0153 tall0154 tall0155
┃ tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162 tall0163 tall0164 tall0165 tall0166 tall0167 tall0168
┃ tall0169 tall0170 tall0171 tall0172 tall0173 tall0174 tall0175 tall0176 tall0177 tall0178 tall0179 tall0180 tall0181
┃ tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188 tall0189 tall0190 tall0191 tall0192 tall0193 tall0194
┃ tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203 tall0204 tall0205 tall0206 tall0207
┃ tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215 tall0216 tall0217 tall0218 tall0219 tall0220
┃ tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227 tall0228 tall0229 tall0230 tall0231 tall0232 tall0233
┃ tall0234 tall0235 tall0236 tall0237 tall0238 tall0239 tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246
┃ tall0247 tall0248 tall0249 tall0250 tall0251 tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259
┃
╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 Interactive · Manual Approval · @ files/sessions · # issues                                                      gpt-5)~" },
    PromptScreen{ L"copilot", L"typed", LR"~(  Current   Sessions   Issues   Pull requests   Gists

╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
│                                                                                                                    │
│  ╭─╮╭─╮                             │  Getting started                                                             │
│  ╰─╯╰─╯  Copilot v1.0.129 uses AI.  │  Use the tabs above to explore your sessions and pull requests               │
│  █ ▘▝ █  Check for mistakes.        │  /init — Initialize Copilot instructions for this repository                 │
│   ▔▔▔▔                              │                                                                              │
│                                                                                                                    │
╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ● No Copilot instructions found for this repository. Run /init to generate them.

 ! Model "gpt-5" works best with wireApi: "responses". Set COPILOT_PROVIDER_WIRE_API=responses to enable full model
   capabilities.

 ! Model "gpt-5" is not in the built-in catalog. Using defaults for: prompt tokens
   (COPILOT_PROVIDER_MAX_PROMPT_TOKENS), output tokens (COPILOT_PROVIDER_MAX_OUTPUT_TOKENS). Run  copilot help
   providers  for configuration details.

 ! Model catalog ownership cannot be verified for the active credentials; omitting model ID completions

 ● MCP Servers reloaded: 1 server connected












 ~/w [⎇ main]                                                           Run on: This computer ctrl+e change environment
╻▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
┃ zebra draft
╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 Interactive · Manual Approval · @ files/sessions · # issues                                                      gpt-5)~" },
    PromptScreen{ L"copilot", L"wrap", LR"~(  Current   Sessions   Issues   Pull requests   Gists

╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
│                                                                                                                    │
│  ╭─╮╭─╮                             │  Getting started                                                             │
│  ╰─╯╰─╯  Copilot v1.0.129 uses AI.  │  Use the tabs above to explore your sessions and pull requests               │
│  █ ▘▝ █  Check for mistakes.        │  /init — Initialize Copilot instructions for this repository                 │
│   ▔▔▔▔                              │                                                                              │
│                                                                                                                    │
╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ● No Copilot instructions found for this repository. Run /init to generate them.

 ! Model "gpt-5" works best with wireApi: "responses". Set COPILOT_PROVIDER_WIRE_API=responses to enable full model
   capabilities.

 ! Model "gpt-5" is not in the built-in catalog. Using defaults for: prompt tokens
   (COPILOT_PROVIDER_MAX_PROMPT_TOKENS), output tokens (COPILOT_PROVIDER_MAX_OUTPUT_TOKENS). Run  copilot help
   providers  for configuration details.

 ! Model catalog ownership cannot be verified for the active credentials; omitting model ID completions

 ● MCP Servers reloaded: 1 server connected









 ~/w [⎇ main]                                                           Run on: This computer ctrl+e change environment
╻▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
┃ zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012 word013
┃ word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026 word027
┃ word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040 word041
┃ word042 word043 word044
╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 Interactive · Manual Approval · @ files/sessions · # issues                                                      gpt-5)~" },
    PromptScreen{ L"gemini", L"empty", LR"~(
 ▝▜▄     Gemini CLI v0.74.1
   ▝▜▄
  ▗▟▀    Authenticated with gemini-api-key /auth
 ▝▀


Tips for getting started:
1. Create GEMINI.md files to customize your interactions
2. /help for more information
3. Ask coding questions, edit code or run commands
4. Be specific for the best results


                                                                                                        ? for shortcuts
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Shift+Tab to accept edits
▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 >   Type your message or @path/to/file
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 workspace (/directory)                                        sandbox                                           /model
 ~/w                                                           no sandbox                                          Auto)~" },
    PromptScreen{ L"gemini", L"lines", LR"~(
 ▝▜▄     Gemini CLI v0.74.1
   ▝▜▄
  ▗▟▀    Authenticated with gemini-api-key /auth
 ▝▀


Tips for getting started:
1. Create GEMINI.md files to customize your interactions
2. /help for more information
3. Ask coding questions, edit code or run commands
4. Be specific for the best results



────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Shift+Tab to accept edits
▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 > zebra one
     indented two

   four
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 workspace (/directory)                                        sandbox                                           /model
 ~/w                                                           no sandbox                                          Auto)~" },
    PromptScreen{ L"gemini", L"long", LR"~(
 ▝▜▄     Gemini CLI v0.74.1
   ▝▜▄
  ▗▟▀    Authenticated with gemini-api-key /auth
 ▝▀


Tips for getting started:
1. Create GEMINI.md files to customize your interactions
2. /help for more information
3. Ask coding questions, edit code or run commands
4. Be specific for the best results



────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Shift+Tab to accept edits
▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 > xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
   xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
   xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 workspace (/directory)                                        sandbox                                           /model
 ~/w                                                           no sandbox                                          Auto)~" },
    PromptScreen{ L"gemini", L"tall", LR"~(
 ▝▜▄     Gemini CLI v0.74.1
   ▝▜▄
  ▗▟▀    Authenticated with gemini-api-key /auth
 ▝▀


Tips for getting started:
1. Create GEMINI.md files to customize your interactions
2. /help for more information
3. Ask coding questions, edit code or run commands
4. Be specific for the best results



────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Shift+Tab to accept edits
▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 > tall0144 tall0145 tall0146 tall0147 tall0148 tall0149 tall0150 tall0151 tall0152 tall0153 tall0154 tall0155
   tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162 tall0163 tall0164 tall0165 tall0166 tall0167
   tall0168 tall0169 tall0170 tall0171 tall0172 tall0173 tall0174 tall0175 tall0176 tall0177 tall0178 tall0179
   tall0180 tall0181 tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188 tall0189 tall0190 tall0191
   tall0192 tall0193 tall0194 tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203
   tall0204 tall0205 tall0206 tall0207 tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215
   tall0216 tall0217 tall0218 tall0219 tall0220 tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227
   tall0228 tall0229 tall0230 tall0231 tall0232 tall0233 tall0234 tall0235 tall0236 tall0237 tall0238 tall0239
   tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246 tall0247 tall0248 tall0249 tall0250 tall0251
   tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 workspace (/directory)                                        sandbox                                           /model
 ~/w                                                           no sandbox                                          Auto)~" },
    PromptScreen{ L"gemini", L"typed", LR"~(
 ▝▜▄     Gemini CLI v0.74.1
   ▝▜▄
  ▗▟▀    Authenticated with gemini-api-key /auth
 ▝▀


Tips for getting started:
1. Create GEMINI.md files to customize your interactions
2. /help for more information
3. Ask coding questions, edit code or run commands
4. Be specific for the best results



────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Shift+Tab to accept edits
▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 > zebra draft
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 workspace (/directory)                                        sandbox                                           /model
 ~/w                                                           no sandbox                                          Auto)~" },
    PromptScreen{ L"gemini", L"wrap", LR"~(
 ▝▜▄     Gemini CLI v0.74.1
   ▝▜▄
  ▗▟▀    Authenticated with gemini-api-key /auth
 ▝▀


Tips for getting started:
1. Create GEMINI.md files to customize your interactions
2. /help for more information
3. Ask coding questions, edit code or run commands
4. Be specific for the best results

 Press Ctrl+C again to exit.

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Shift+Tab to accept edits
▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 > zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012
   word013 word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026
   word027 word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040
   word041 word042 word043 word044
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 workspace (/directory)                                        sandbox                                           /model
 ~/w                                                           no sandbox                                          Auto)~" },
    PromptScreen{ L"kilo", L"empty", LR"~(









                                   ██  ██ ██🬺🬏   ██  ██   ██🬺🬏     ████ ██     ██🬺🬏
                                   ████🬺🬏 ▀▀██   ██  ▀▀ ██▀▀██   ██▀▀▀▀ ██     ▀▀██
                                   ██  ██ ██████ 🬁🬬████ 🬁🬬██▀▀   🬁🬬████ 🬁🬬████ ██████
                                   ▀▀  ▀▀ ▀▀▀▀▀▀   ▀▀▀▀   ▀▀       ▀▀▀▀   ▀▀▀▀ ▀▀▀▀▀▀


                       ┃
                       ┃  Ask anything... "Fix a TODO in the codebase"
                       ┃
                       ┃  Code  · GPT-5.6 Terra Pro OpenAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                      ctrl+t variants  tab agents  ctrl+p commands








                                 ● Tip Create JSON theme files in .kilo/themes/ directory







  ~/w:main                                                                                                      7.11.3)~" },
    PromptScreen{ L"kilo", L"lines", LR"~(








                                   ██  ██ ██🬺🬏   ██  ██   ██🬺🬏     ████ ██     ██🬺🬏
                                   ████🬺🬏 ▀▀██   ██  ▀▀ ██▀▀██   ██▀▀▀▀ ██     ▀▀██
                                   ██  ██ ██████ 🬁🬬████ 🬁🬬██▀▀   🬁🬬████ 🬁🬬████ ██████
                                   ▀▀  ▀▀ ▀▀▀▀▀▀   ▀▀▀▀   ▀▀       ▀▀▀▀   ▀▀▀▀ ▀▀▀▀▀▀


                       ┃
                       ┃  zebra one
                       ┃    indented two
                       ┃
                       ┃  four
                       ┃
                       ┃  Code  · GPT-5.6 Terra Pro OpenAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                      ctrl+t variants  tab agents  ctrl+p commands








                                 ● Tip Create JSON theme files in .kilo/themes/ directory





  ~/w:main                                                                                                      7.11.3)~" },
    PromptScreen{ L"kilo", L"paste", LR"~(









                                   ██  ██ ██🬺🬏   ██  ██   ██🬺🬏     ████ ██     ██🬺🬏
                                   ████🬺🬏 ▀▀██   ██  ▀▀ ██▀▀██   ██▀▀▀▀ ██     ▀▀██
                                   ██  ██ ██████ 🬁🬬████ 🬁🬬██▀▀   🬁🬬████ 🬁🬬████ ██████
                                   ▀▀  ▀▀ ▀▀▀▀▀▀   ▀▀▀▀   ▀▀       ▀▀▀▀   ▀▀▀▀ ▀▀▀▀▀▀


                       ┃
                       ┃  see [Pasted ~30 lines]  tail
                       ┃
                       ┃  Code  · GPT-5.6 Terra Pro OpenAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                      ctrl+t variants  tab agents  ctrl+p commands








                                 ● Tip Create JSON theme files in .kilo/themes/ directory







  ~/w:main                                                                                                      7.11.3)~" },
    PromptScreen{ L"kilo", L"tall", LR"~(



                                   ██  ██ ██🬺🬏   ██  ██   ██🬺🬏     ████ ██     ██🬺🬏
                                   ████🬺🬏 ▀▀██   ██  ▀▀ ██▀▀██   ██▀▀▀▀ ██     ▀▀██
                                   ██  ██ ██████ 🬁🬬████ 🬁🬬██▀▀   🬁🬬████ 🬁🬬████ ██████
                                   ▀▀  ▀▀ ▀▀▀▀▀▀   ▀▀▀▀   ▀▀       ▀▀▀▀   ▀▀▀▀ ▀▀▀▀▀▀


                       ┃
                       ┃  tall0175 tall0176 tall0177 tall0178 tall0179 tall0180 tall0181
                       ┃  tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188
                       ┃  tall0189 tall0190 tall0191 tall0192 tall0193 tall0194 tall0195
                       ┃  tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202
                       ┃  tall0203 tall0204 tall0205 tall0206 tall0207 tall0208 tall0209
                       ┃  tall0210 tall0211 tall0212 tall0213 tall0214 tall0215 tall0216
                       ┃  tall0217 tall0218 tall0219 tall0220 tall0221 tall0222 tall0223
                       ┃  tall0224 tall0225 tall0226 tall0227 tall0228 tall0229 tall0230
                       ┃  tall0231 tall0232 tall0233 tall0234 tall0235 tall0236 tall0237
                       ┃  tall0238 tall0239 tall0240 tall0241 tall0242 tall0243 tall0244
                       ┃  tall0245 tall0246 tall0247 tall0248 tall0249 tall0250 tall0251
                       ┃  tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258
                       ┃  tall0259
                       ┃
                       ┃  Code  · GPT-5.6 Terra Pro OpenAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                      ctrl+t variants  tab agents  ctrl+p commands








                               ● Tip Use /undo to revert the last message and file changes

  ~/w:main                                                                                                      7.11.3)~" },
    PromptScreen{ L"kilo", L"typed", LR"~(









                                   ██  ██ ██🬺🬏   ██  ██   ██🬺🬏     ████ ██     ██🬺🬏
                                   ████🬺🬏 ▀▀██   ██  ▀▀ ██▀▀██   ██▀▀▀▀ ██     ▀▀██
                                   ██  ██ ██████ 🬁🬬████ 🬁🬬██▀▀   🬁🬬████ 🬁🬬████ ██████
                                   ▀▀  ▀▀ ▀▀▀▀▀▀   ▀▀▀▀   ▀▀       ▀▀▀▀   ▀▀▀▀ ▀▀▀▀▀▀


                       ┃
                       ┃  zebra draft
                       ┃
                       ┃  Code  · GPT-5.6 Terra Pro OpenAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                      ctrl+t variants  tab agents  ctrl+p commands








                                 ● Tip Create JSON theme files in .kilo/themes/ directory







  ~/w:main                                                                                                      7.11.3)~" },
    PromptScreen{ L"kilo", L"wrap", LR"~(







                                   ██  ██ ██🬺🬏   ██  ██   ██🬺🬏     ████ ██     ██🬺🬏
                                   ████🬺🬏 ▀▀██   ██  ▀▀ ██▀▀██   ██▀▀▀▀ ██     ▀▀██
                                   ██  ██ ██████ 🬁🬬████ 🬁🬬██▀▀   🬁🬬████ 🬁🬬████ ██████
                                   ▀▀  ▀▀ ▀▀▀▀▀▀   ▀▀▀▀   ▀▀       ▀▀▀▀   ▀▀▀▀ ▀▀▀▀▀▀


                       ┃
                       ┃  zebra word000 word001 word002 word003 word004 word005 word006 word007
                       ┃  word008 word009 word010 word011 word012 word013 word014 word015
                       ┃  word016 word017 word018 word019 word020 word021 word022 word023
                       ┃  word024 word025 word026 word027 word028 word029 word030 word031
                       ┃  word032 word033 word034 word035 word036 word037 word038 word039
                       ┃  word040 word041 word042 word043 word044
                       ┃
                       ┃  Code  · GPT-5.6 Terra Pro OpenAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                      ctrl+t variants  tab agents  ctrl+p commands








                                 ● Tip Create JSON theme files in .kilo/themes/ directory




  ~/w:main                                                                                                      7.11.3)~" },
    PromptScreen{ L"kimi", L"empty", LR"~(

 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │                                                                                                                    │
 │  ▐█▛█▛█▌  Welcome to Kimi Code!                                                                                    │
 │  ▐█████▌  Run /login or /provider to get started.                                                                  │
 │                                                                                                                    │
 │  Directory: /tmp/hc-chn4s457/w                                                                                     │
 │  Session:                                                                                                          │
 │  Model:     not set, run /login or /provider                                                                       │
 │  Version:   2.11.1                                                                                                 │
 │                                                                                                                    │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ✦ K2.8 Preview & K2.7 Code Highspeed will retire on 2027-01-12 at 20:00 (UTC+8)
   Run /model to select another available model before then

   No session yet — one will be created on your first message.

   Kimi Code now starts in fullscreen by default.
   To keep the conversation in your terminal's scrollback, choose Regular in /settings → TUI mode.














 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │ >                                                                                                                  │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯
 ~/w  main                                                                                    /init: generate AGENTS.md
                                                                                                            context: 0%)~" },
    PromptScreen{ L"kimi", L"lines", LR"~(

 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │                                                                                                                    │
 │  ▐█▛█▛█▌  Welcome to Kimi Code!                                                                                    │
 │  ▐█████▌  Run /login or /provider to get started.                                                                  │
 │                                                                                                                    │
 │  Directory: /tmp/hc-chn4s457/w                                                                                     │
 │  Session:                                                                                                          │
 │  Model:     not set, run /login or /provider                                                                       │
 │  Version:   2.11.1                                                                                                 │
 │                                                                                                                    │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ✦ K2.8 Preview & K2.7 Code Highspeed will retire on 2027-01-12 at 20:00 (UTC+8)
   Run /model to select another available model before then

   No session yet — one will be created on your first message.

   Kimi Code now starts in fullscreen by default.
   To keep the conversation in your terminal's scrollback, choose Regular in /settings → TUI mode.











 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │ > zebra one                                                                                                        │
 │     indented two                                                                                                   │
 │                                                                                                                    │
 │   four                                                                                                             │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯
 ~/w  main                                                           /goal for multi-step work with a clear finish line
                                                                                                            context: 0%)~" },
    PromptScreen{ L"kimi", L"long", LR"~(

 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │                                                                                                                    │
 │  ▐█▛█▛█▌  Welcome to Kimi Code!                                                                                    │
 │  ▐█████▌  Run /login or /provider to get started.                                                                  │
 │                                                                                                                    │
 │  Directory: /tmp/hc-306vmjy5/w                                                                                     │
 │  Session:                                                                                                          │
 │  Model:     not set, run /login or /provider                                                                       │
 │  Version:   2.11.1                                                                                                 │
 │                                                                                                                    │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

   No session yet — one will be created on your first message.

   Kimi Code now starts in fullscreen by default.
   To keep the conversation in your terminal's scrollback, choose Regular in /settings → TUI mode.















 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │ > xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx   │
 │   xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx   │
 │   xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end                             │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯
 ~/w  main                                                                                    /init: generate AGENTS.md
                                                                                                            context: 0%)~" },
    PromptScreen{ L"kimi", L"paste", LR"~(

 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │                                                                                                                    │
 │  ▐█▛█▛█▌  Welcome to Kimi Code!                                                                                    │
 │  ▐█████▌  Run /login or /provider to get started.                                                                  │
 │                                                                                                                    │
 │  Directory: /tmp/hc-chn4s457/w                                                                                     │
 │  Session:                                                                                                          │
 │  Model:     not set, run /login or /provider                                                                       │
 │  Version:   2.11.1                                                                                                 │
 │                                                                                                                    │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ✦ K2.8 Preview & K2.7 Code Highspeed will retire on 2027-01-12 at 20:00 (UTC+8)
   Run /model to select another available model before then

   No session yet — one will be created on your first message.

   Kimi Code now starts in fullscreen by default.
   To keep the conversation in your terminal's scrollback, choose Regular in /settings → TUI mode.














 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │ > see [paste #1 +30 lines] tail                                                                                    │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯
 ~/w  main                                                                  @: mention files | ! to run a shell command
                                                                                                            context: 0%)~" },
    PromptScreen{ L"kimi", L"tall", LR"~(

 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │                                                                                                                    │
 │  ▐█▛█▛█▌  Welcome to Kimi Code!                                                                                    │
 │  ▐█████▌  Run /login or /provider to get started.                                                                  │
 │                                                                                                                    │
 │  Directory: /tmp/hc-wqp8zxlg/w                                                                                     │
 │  Session:                                                                                                          │
 │  Model:     not set, run /login or /provider                                                                       │
 │  Version:   2.11.1                                                                                                 │
 │                                                                                                                    │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ✦ K2.8 Preview & K2.7 Code Highspeed will retire on 2027-01-12 at 20:00 (UTC+8)
   Run /model to select another available model before then

   No session yet — one will be created on your first message.

   Kimi Code now starts in fullscreen by default.
   To keep the conversation in your terminal's scrollback, choose Regular in /settings → TUI mode.



 ╭──────────────────────────────────────────────────── ↑ 10 more ─────────────────────────────────────────────────────╮
 │ > tall0120 tall0121 tall0122 tall0123 tall0124 tall0125 tall0126 tall0127 tall0128 tall0129 tall0130 tall0131      │
 │   tall0132 tall0133 tall0134 tall0135 tall0136 tall0137 tall0138 tall0139 tall0140 tall0141 tall0142 tall0143      │
 │   tall0144 tall0145 tall0146 tall0147 tall0148 tall0149 tall0150 tall0151 tall0152 tall0153 tall0154 tall0155      │
 │   tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162 tall0163 tall0164 tall0165 tall0166 tall0167      │
 │   tall0168 tall0169 tall0170 tall0171 tall0172 tall0173 tall0174 tall0175 tall0176 tall0177 tall0178 tall0179      │
 │   tall0180 tall0181 tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188 tall0189 tall0190 tall0191      │
 │   tall0192 tall0193 tall0194 tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203      │
 │   tall0204 tall0205 tall0206 tall0207 tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215      │
 │   tall0216 tall0217 tall0218 tall0219 tall0220 tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227      │
 │   tall0228 tall0229 tall0230 tall0231 tall0232 tall0233 tall0234 tall0235 tall0236 tall0237 tall0238 tall0239      │
 │   tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246 tall0247 tall0248 tall0249 tall0250 tall0251      │
 │   tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259                                          │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯
 ~/w  main                shift-tab to Plan mode to review the approach before Kimi edits files. | /model: switch model
                                                                                                            context: 0%)~" },
    PromptScreen{ L"kimi", L"typed", LR"~(

 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │                                                                                                                    │
 │  ▐█▛█▛█▌  Welcome to Kimi Code!                                                                                    │
 │  ▐█████▌  Run /login or /provider to get started.                                                                  │
 │                                                                                                                    │
 │  Directory: /tmp/hc-chn4s457/w                                                                                     │
 │  Session:                                                                                                          │
 │  Model:     not set, run /login or /provider                                                                       │
 │  Version:   2.11.1                                                                                                 │
 │                                                                                                                    │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ✦ K2.8 Preview & K2.7 Code Highspeed will retire on 2027-01-12 at 20:00 (UTC+8)
   Run /model to select another available model before then

   No session yet — one will be created on your first message.

   Kimi Code now starts in fullscreen by default.
   To keep the conversation in your terminal's scrollback, choose Regular in /settings → TUI mode.














 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │ > zebra draft                                                                                                      │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯
 ~/w  main                                                                                    /init: generate AGENTS.md
                                                                                                            context: 0%)~" },
    PromptScreen{ L"kimi", L"wrap", LR"~(

 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │                                                                                                                    │
 │  ▐█▛█▛█▌  Welcome to Kimi Code!                                                                                    │
 │  ▐█████▌  Run /login or /provider to get started.                                                                  │
 │                                                                                                                    │
 │  Directory: /tmp/hc-chn4s457/w                                                                                     │
 │  Session:                                                                                                          │
 │  Model:     not set, run /login or /provider                                                                       │
 │  Version:   2.11.1                                                                                                 │
 │                                                                                                                    │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯

 ✦ K2.8 Preview & K2.7 Code Highspeed will retire on 2027-01-12 at 20:00 (UTC+8)
   Run /model to select another available model before then

   No session yet — one will be created on your first message.

   Kimi Code now starts in fullscreen by default.
   To keep the conversation in your terminal's scrollback, choose Regular in /settings → TUI mode.











 ╭────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╮
 │ > zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012    │
 │   word013 word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025          │
 │   word026 word027 word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038          │
 │   word039 word040 word041 word042 word043 word044                                                                  │
 ╰────────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯
 ~/w  main                                                           /goal for multi-step work with a clear finish line
                                                                                                            context: 0%)~" },
    PromptScreen{ L"letta", L"empty", LR"~(
 ✓ Setup complete!
 Local mode enabled. Agents you create now will be stored on this device. To sign into Letta Cloud later, run `letta
 setup` or `letta backend cloud`.


             Letta Code v0.34.23
             Claude Opus 4.8 · Local
             ~/w



• Starting new conversation with Tutor
  → /rename    name your agent
  → /init      initialize your agent's memory
  → /login     sign in with Letta
  → /agents    list all agents
  → /resume    resume a previous conversation

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
›
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
                                                                                                 Tutor · Claude Opus 4.8)~" },
    PromptScreen{ L"letta", L"lines", LR"~(
 ✓ Setup complete!
 Local mode enabled. Agents you create now will be stored on this device. To sign into Letta Cloud later, run `letta
 setup` or `letta backend cloud`.


             Letta Code v0.34.23
             Claude Opus 4.8 · Local
             ~/w



• Starting new conversation with Tutor
  → /rename    name your agent
  → /init      initialize your agent's memory
  → /login     sign in with Letta
  → /agents    list all agents
  → /resume    resume a previous conversation

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
› zebra one↵  indented two↵↵four
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
                                                                                                 Tutor · Claude Opus 4.8)~" },
    PromptScreen{ L"letta", L"long", LR"~(
 ✓ Setup complete!
 Local mode enabled. Agents you create now will be stored on this device. To sign into Letta Cloud later, run `letta
 setup` or `letta backend cloud`.


             Letta Code v0.34.23
             Claude Opus 4.8 · Local
             ~/w



• Starting new conversation with Tutor
  → /rename    name your agent
  → /init      initialize your agent's memory
  → /login     sign in with Letta
  → /agents    list all agents
  → /resume    resume a previous conversation

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
› xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
                                                                                                 Tutor · Claude Opus 4.8)~" },
    PromptScreen{ L"letta", L"paste", LR"~(
 ✓ Setup complete!
 Local mode enabled. Agents you create now will be stored on this device. To sign into Letta Cloud later, run `letta
 setup` or `letta backend cloud`.


             Letta Code v0.34.23
             Claude Opus 4.8 · Local
             ~/w



• Starting new conversation with Tutor
  → /rename    name your agent
  → /init      initialize your agent's memory
  → /login     sign in with Letta
  → /agents    list all agents
  → /resume    resume a previous conversation

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
› see [Pasted text #1 +30 lines] tail
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
                                                                                                 Tutor · Claude Opus 4.8)~" },
    PromptScreen{ L"letta", L"tall", LR"~(

             Letta Code v0.34.23
             Claude Opus 4.8 · Local
             ~/w



• Starting new conversation with Tutor
  → /rename    name your agent
  → /init      initialize your agent's memory
  → /login     sign in with Letta
  → /agents    list all agents
  → /resume    resume a previous conversation

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
› tall0000 tall0001 tall0002 tall0003 tall0004 tall0005 tall0006 tall0007 tall0008 tall0009 tall0010 tall0011 tall0012
  tall0013 tall0014 tall0015 tall0016 tall0017 tall0018 tall0019 tall0020 tall0021 tall0022 tall0023 tall0024 tall0025
  tall0026 tall0027 tall0028 tall0029 tall0030 tall0031 tall0032 tall0033 tall0034 tall0035 tall0036 tall0037 tall0038
  tall0039 tall0040 tall0041 tall0042 tall0043 tall0044 tall0045 tall0046 tall0047 tall0048 tall0049 tall0050 tall0051
  tall0052 tall0053 tall0054 tall0055 tall0056 tall0057 tall0058 tall0059 tall0060 tall0061 tall0062 tall0063 tall0064
  tall0065 tall0066 tall0067 tall0068 tall0069 tall0070 tall0071 tall0072 tall0073 tall0074 tall0075 tall0076 tall0077
  tall0078 tall0079 tall0080 tall0081 tall0082 tall0083 tall0084 tall0085 tall0086 tall0087 tall0088 tall0089 tall0090
  tall0091 tall0092 tall0093 tall0094 tall0095 tall0096 tall0097 tall0098 tall0099 tall0100 tall0101 tall0102 tall0103
  tall0104 tall0105 tall0106 tall0107 tall0108 tall0109 tall0110 tall0111 tall0112 tall0113 tall0114 tall0115 tall0116
  tall0117 tall0118 tall0119 tall0120 tall0121 tall0122 tall0123 tall0124 tall0125 tall0126 tall0127 tall0128 tall0129
  tall0130 tall0131 tall0132 tall0133 tall0134 tall0135 tall0136 tall0137 tall0138 tall0139 tall0140 tall0141 tall0142
  tall0143 tall0144 tall0145 tall0146 tall0147 tall0148 tall0149 tall0150 tall0151 tall0152 tall0153 tall0154 tall0155
  tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162 tall0163 tall0164 tall0165 tall0166 tall0167 tall0168
  tall0169 tall0170 tall0171 tall0172 tall0173 tall0174 tall0175 tall0176 tall0177 tall0178 tall0179 tall0180 tall0181
  tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188 tall0189 tall0190 tall0191 tall0192 tall0193 tall0194
  tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203 tall0204 tall0205 tall0206 tall0207
  tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215 tall0216 tall0217 tall0218 tall0219 tall0220
  tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227 tall0228 tall0229 tall0230 tall0231 tall0232 tall0233
  tall0234 tall0235 tall0236 tall0237 tall0238 tall0239 tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246
  tall0247 tall0248 tall0249 tall0250 tall0251 tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
                                                                                                 Tutor · Claude Opus 4.8)~" },
    PromptScreen{ L"letta", L"typed", LR"~(
 ✓ Setup complete!
 Local mode enabled. Agents you create now will be stored on this device. To sign into Letta Cloud later, run `letta
 setup` or `letta backend cloud`.


             Letta Code v0.34.23
             Claude Opus 4.8 · Local
             ~/w



• Starting new conversation with Tutor
  → /rename    name your agent
  → /init      initialize your agent's memory
  → /login     sign in with Letta
  → /agents    list all agents
  → /resume    resume a previous conversation

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
› zebra draft
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
                                                                                                 Tutor · Claude Opus 4.8)~" },
    PromptScreen{ L"letta", L"wrap", LR"~(
 ✓ Setup complete!
 Local mode enabled. Agents you create now will be stored on this device. To sign into Letta Cloud later, run `letta
 setup` or `letta backend cloud`.


             Letta Code v0.34.23
             Claude Opus 4.8 · Local
             ~/w



• Starting new conversation with Tutor
  → /rename    name your agent
  → /init      initialize your agent's memory
  → /login     sign in with Letta
  → /agents    list all agents
  → /resume    resume a previous conversation

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
› zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012 word013
  word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026 word027
  word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040 word041
  word042 word043 word044
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
                                                                                                 Tutor · Claude Opus 4.8)~" },
    PromptScreen{ L"mastracode", L"empty", LR"~(
    ⣠⣶⣶⣄  ⣠⣶⣶⣄      Mastra Code v0.52.3
    ⢻⣿⣿⣿  ⣿⣿⣿⡟
  ⢀⣀ ⠈⠻⣿⣄⣠⣿⠟⢻⣷⣀⡀    Project: w
 ⢰⣿⣿⣿⡄ ⣿⣿⣿⣿ ⢸⣿⣿⣿⡆   Resource ID: w-c343d891552d
 ⠈⠻⠿⠟⠁ ⠙⠿⠿⠋ ⠈⠻⠿⠟⠁

   shift+tab  cycle modes ·  /help  info & shortcuts


▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 →
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 build · openai/gpt-6.3-astra · 0/70k 0% · ~/w)~" },
    PromptScreen{ L"mastracode", L"lines", LR"~(
    ⣠⣶⣶⣄  ⣠⣶⣶⣄      Mastra Code v0.52.3
    ⢻⣿⣿⣿  ⣿⣿⣿⡟
  ⢀⣀ ⠈⠻⣿⣄⣠⣿⠟⢻⣷⣀⡀    Project: w
 ⢰⣿⣿⣿⡄ ⣿⣿⣿⣿ ⢸⣿⣿⣿⡆   Resource ID: w-c343d891552d
 ⠈⠻⠿⠟⠁ ⠙⠿⠿⠋ ⠈⠻⠿⠟⠁

   shift+tab  cycle modes ·  /help  info & shortcuts


▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 → zebra one
     indented two

   four
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 build · openai/gpt-6.3-astra · 0/70k 0% · ~/w)~" },
    PromptScreen{ L"mastracode", L"long", LR"~(
    ⣠⣶⣶⣄  ⣠⣶⣶⣄      Mastra Code v0.52.3
    ⢻⣿⣿⣿  ⣿⣿⣿⡟
  ⢀⣀ ⠈⠻⣿⣄⣠⣿⠟⢻⣷⣀⡀    Project: w
 ⢰⣿⣿⣿⡄ ⣿⣿⣿⣿ ⢸⣿⣿⣿⡆   Resource ID: w-d17a4ce9d81e
 ⠈⠻⠿⠟⠁ ⠙⠿⠿⠋ ⠈⠻⠿⠟⠁

   shift+tab  cycle modes ·  /help  info & shortcuts


▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 → xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
   xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
   xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 build · openai/gpt-6.3-astra · 0/70k 0% · ~/w)~" },
    PromptScreen{ L"mastracode", L"paste", LR"~(
    ⣠⣶⣶⣄  ⣠⣶⣶⣄      Mastra Code v0.52.3
    ⢻⣿⣿⣿  ⣿⣿⣿⡟
  ⢀⣀ ⠈⠻⣿⣄⣠⣿⠟⢻⣷⣀⡀    Project: w
 ⢰⣿⣿⣿⡄ ⣿⣿⣿⣿ ⢸⣿⣿⣿⡆   Resource ID: w-c343d891552d
 ⠈⠻⠿⠟⠁ ⠙⠿⠿⠋ ⠈⠻⠿⠟⠁

   shift+tab  cycle modes ·  /help  info & shortcuts


▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 → see [paste #1 +30 lines] tail
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 build · openai/gpt-6.3-astra · 0/70k 0% · ~/w)~" },
    PromptScreen{ L"mastracode", L"tall", LR"~(
    ⣠⣶⣶⣄  ⣠⣶⣶⣄      Mastra Code v0.52.3
    ⢻⣿⣿⣿  ⣿⣿⣿⡟
  ⢀⣀ ⠈⠻⣿⣄⣠⣿⠟⢻⣷⣀⡀    Project: w
 ⢰⣿⣿⣿⡄ ⣿⣿⣿⣿ ⢸⣿⣿⣿⡆   Resource ID: w-0e4c6d103510
 ⠈⠻⠿⠟⠁ ⠙⠿⠿⠋ ⠈⠻⠿⠟⠁

   shift+tab  cycle modes ·  /help  info & shortcuts


▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 → tall0120 tall0121 tall0122 tall0123 tall0124 tall0125 tall0126 tall0127 tall0128 tall0129 tall0130 tall0131
   tall0132 tall0133 tall0134 tall0135 tall0136 tall0137 tall0138 tall0139 tall0140 tall0141 tall0142 tall0143
   tall0144 tall0145 tall0146 tall0147 tall0148 tall0149 tall0150 tall0151 tall0152 tall0153 tall0154 tall0155
   tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162 tall0163 tall0164 tall0165 tall0166 tall0167
   tall0168 tall0169 tall0170 tall0171 tall0172 tall0173 tall0174 tall0175 tall0176 tall0177 tall0178 tall0179
   tall0180 tall0181 tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188 tall0189 tall0190 tall0191
   tall0192 tall0193 tall0194 tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203
   tall0204 tall0205 tall0206 tall0207 tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215
   tall0216 tall0217 tall0218 tall0219 tall0220 tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227
   tall0228 tall0229 tall0230 tall0231 tall0232 tall0233 tall0234 tall0235 tall0236 tall0237 tall0238 tall0239
   tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246 tall0247 tall0248 tall0249 tall0250 tall0251
   tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 build · openai/gpt-6.3-astra · 0/70k 0% · ~/w)~" },
    PromptScreen{ L"mastracode", L"typed", LR"~(
    ⣠⣶⣶⣄  ⣠⣶⣶⣄      Mastra Code v0.52.3
    ⢻⣿⣿⣿  ⣿⣿⣿⡟
  ⢀⣀ ⠈⠻⣿⣄⣠⣿⠟⢻⣷⣀⡀    Project: w
 ⢰⣿⣿⣿⡄ ⣿⣿⣿⣿ ⢸⣿⣿⣿⡆   Resource ID: w-c343d891552d
 ⠈⠻⠿⠟⠁ ⠙⠿⠿⠋ ⠈⠻⠿⠟⠁

   shift+tab  cycle modes ·  /help  info & shortcuts


▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 → zebra draft
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 build · openai/gpt-6.3-astra · 0/70k 0% · ~/w)~" },
    PromptScreen{ L"mastracode", L"wrap", LR"~(
    ⣠⣶⣶⣄  ⣠⣶⣶⣄      Mastra Code v0.52.3
    ⢻⣿⣿⣿  ⣿⣿⣿⡟
  ⢀⣀ ⠈⠻⣿⣄⣠⣿⠟⢻⣷⣀⡀    Project: w
 ⢰⣿⣿⣿⡄ ⣿⣿⣿⣿ ⢸⣿⣿⣿⡆   Resource ID: w-c343d891552d
 ⠈⠻⠿⠟⠁ ⠙⠿⠿⠋ ⠈⠻⠿⠟⠁

   shift+tab  cycle modes ·  /help  info & shortcuts


▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄
 → zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012
   word013 word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026
   word027 word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040
   word041 word042 word043 word044
▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
 build · openai/gpt-6.3-astra · 0/70k 0% · ~/w)~" },
    PromptScreen{ L"omp", L"empty", LR"~(               ✦ ·            ·                                           ·                                     ·
                                             ·                                                       ✦
                                                   ✧
                         ·                                                             ·
                       ✦
                                                                      ·                                        ✦
                                                                                                                ·



                                         ✧                                                               ·
                                                                                                     ✦
              ·                           ✦
   ·
                                                           ✦
                                                      ████████████
                                                         ██  ██
                                                         ██  ██
                                                         ▒▒  ██
                                                             ██

                                                     ✓ Setup saved
                                             Handing off to the normal CLI…

    ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━────
                                            ████████████
                                               ██  ██       ▄▀▀▄ █▀▄▀▄ █▀▀▄
                                               ██  ██       ▀▄▄▀ █ █ █ █▄▄▀
                                               ▒▒  ██                  █
                                                   ██       v19.8.15
                                                                         ✦
                                     ·   ✦  ✧            ✦                       ✦            ✧                        ✦
                                                 ✧
                                                     ✦                                                           ✦

           ✧
╰─                                                                                          ⇧⇥ to change thinking effort)~" },
    PromptScreen{ L"omp", L"lines", LR"~(               ✦ ·            ·                                           ·                                     ·
                                             ·                                                       ✦
                                                   ✧
                         ·                                                             ·
                       ✦
                                                                      ·                                        ✦
                                                                                                                ·



                                         ✧                                                               ·
                                                                                                     ✦
              ·                           ✦
   ·
                                                           ✦
                                                      ████████████
                                                         ██  ██
                                                         ██  ██
                                                         ▒▒  ██
                                                             ██

                                                     ✓ Setup saved
                                             Handing off to the normal CLI…

    ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━────
                                            ████████████
                                               ██  ██       ▄▀▀▄ █▀▄▀▄ █▀▀▄
                                               ██  ██       ▀▄▄▀ █ █ █ █▄▄▀
                                               ▒▒  ██                  █
                                                   ██       v19.8.15
                                                                         ✦
                                     ·   ✦  ✧            ✦                       ✦            ✧                        ✦
                                                 ✧
                                                     ✦                                                           ✦

           ✧
╰─ zebra one
     indented two

   four)~" },
    PromptScreen{ L"omp", L"long", LR"~(               ✦ ·            ·                                           ·                                     ·
                                             ·                                                       ✦
                                                   ✧
                         ·                                                             ·
                       ✦
                                                                      ·                                        ✦
                                                                                                                ·



                                         ✧                                                               ·
                                                                                                     ✦
              ·                           ✦
   ·
                                                           ✦
                                                      ████████████
                                                         ██  ██
                                                         ██  ██
                                                         ▒▒  ██
                                                             ██

                                                     ✓ Setup saved
                                             Handing off to the normal CLI…

    ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━────
                                            ████████████
                                               ██  ██       ▄▀▀▄ █▀▄▀▄ █▀▀▄
                                               ██  ██       ▀▄▄▀ █ █ █ █▄▄▀
                                               ▒▒  ██                  █
                                                   ██       v19.8.15
                                                                         ✦
                                     ·   ✦  ✧            ✦                       ✦            ✧                        ✦
                                                 ✧
                                                     ✦                                                           ✦

           ✧
╰─ xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
   xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
   xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end)~" },
    PromptScreen{ L"omp", L"paste", LR"~(               ✦ ·            ·                                           ·                                     ·
                                             ·                                                       ✦
                                                   ✧
                         ·                                                             ·
                       ✦
                                                                      ·                                        ✦
                                                                                                                ·



                                         ✧                                                               ·
                                                                                                     ✦
              ·                           ✦
   ·
                                                           ✦
                                                      ████████████
                                                         ██  ██
                                                         ██  ██
                                                         ▒▒  ██
                                                             ██

                                                     ✓ Setup saved
                                             Handing off to the normal CLI…

    ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━────
                                            ████████████
                                               ██  ██       ▄▀▀▄ █▀▄▀▄ █▀▀▄
                                               ██  ██       ▀▄▄▀ █ █ █ █▄▄▀
                                               ▒▒  ██                  █
                                                   ██       v19.8.15
                                                                         ✦
                                     ·   ✦  ✧            ✦                       ✦            ✧                        ✦
                                                 ✧
                                                     ✦                                                           ✦

╭── 📄 #1 ───╮
│zebra line 0│
│zebra line 1│
│zebra line 2│
╰─ see 📄 #1  tailored)~" },
    PromptScreen{ L"omp", L"tall", LR"~(               ✦ ·            ·                                           ·                                     ·
                                             ·                                                       ✦
                                                   ✧
                         ·                                                             ·
                       ✦
                                                                      ·                                        ✦
                                                                                                                ·



                                         ✧                                                               ·
                                                                                                     ✦
              ·                           ✦
   ·
                                                           ✦
                                                      ████████████
                                                         ██  ██
                                                         ██  ██
                                                         ▒▒  ██
                                                             ██

                                                     ✓ Setup saved
                                             Handing off to the normal CLI…

╰─ tall0052 tall0053 tall0054 tall0055 tall0056 tall0057 tall0058 tall0059 tall0060 tall0061 tall0062 tall0063 tall0064
                                                   ██       v19.8.15
                                                                         ✦
                                     ·   ✦  ✧            ✦                       ✦            ✧                        ✦
                                                 ✧
                                                     ✦                                                           ✦

           ✧
╰─ tall0000 tall0001 tall0002 tall0003 tall0004 tall0005 tall0006 tall0007 tall0008 tall0009 tall0010 tall0011 tall0012
   tall0013 tall0014 tall0015 tall0016 tall0017 tall0018 tall0019 tall0020 tall0021 tall0022 tall0023 tall0024 tall0025
   tall0026 tall0027 tall0028 tall0029 tall0030 tall0031 tall0032 tall0033 tall0034 tall0035 tall0036 tall0037 tall0038
   tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203 tall0204 tall0205 tall0206 tall0207
   tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215 tall0216 tall0217 tall0218 tall0219 tall0220
   tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227 tall0228 tall0229 tall0230 tall0231 tall0232 tall0233
   tall0234 tall0235 tall0236 tall0237 tall0238 tall0239 tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246
   tall0247 tall0248 tall0249 tall0250 tall0251 tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259)~" },
    PromptScreen{ L"omp", L"typed", LR"~(               ✦ ·            ·                                           ·                                     ·
                                             ·                                                       ✦
                                                   ✧
                         ·                                                             ·
                       ✦
                                                                      ·                                        ✦
                                                                                                                ·



                                         ✧                                                               ·
                                                                                                     ✦
              ·                           ✦
   ·
                                                           ✦
                                                      ████████████
                                                         ██  ██
                                                         ██  ██
                                                         ▒▒  ██
                                                             ██

                                                     ✓ Setup saved
                                             Handing off to the normal CLI…

    ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━────
                                            ████████████
                                               ██  ██       ▄▀▀▄ █▀▄▀▄ █▀▀▄
                                               ██  ██       ▀▄▄▀ █ █ █ █▄▄▀
                                               ▒▒  ██                  █
                                                   ██       v19.8.15
                                                                         ✦
                                     ·   ✦  ✧            ✦                       ✦            ✧                        ✦
                                                 ✧
                                                     ✦                                                           ✦

           ✧
╰─ zebra draft)~" },
    PromptScreen{ L"omp", L"wrap", LR"~(               ✦ ·            ·                                           ·                                     ·
                                             ·                                                       ✦
                                                   ✧
                         ·                                                             ·
                       ✦
                                                                      ·                                        ✦
                                                                                                                ·



                                         ✧                                                               ·
                                                                                                     ✦
              ·                           ✦
   ·
                                                           ✦
                                                      ████████████
                                                         ██  ██
                                                         ██  ██
                                                         ▒▒  ██
                                                             ██

                                                     ✓ Setup saved
                                             Handing off to the normal CLI…

    ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━────
                                            ████████████
                                               ██  ██       ▄▀▀▄ █▀▄▀▄ █▀▀▄
                                               ██  ██       ▀▄▄▀ █ █ █ █▄▄▀
                                               ▒▒  ██                  █
                                                   ██       v19.8.15
                                                                         ✦
                                     ·   ✦  ✧            ✦                       ✦            ✧                        ✦
                                                 ✧
                                                     ✦                                                           ✦

           ✧
╰─ zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012 word013
   word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026 word027
   word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040 word041
   word042 word043 word044)~" },
    PromptScreen{ L"opencode", L"empty", LR"~(












                                                                          ▄
                                         █▀▀█ █▀▀█ █▀▀█ █▀▀▄ █▀▀▀ █▀▀█ █▀▀█ █▀▀█
                                         █  █ █  █ █▀▀▀ █  █ █    █  █ █  █ █▀▀▀
                                         ▀▀▀▀ █▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀

                                           /update to upgrade to OpenCode 2.0

                       ┃
                       ┃  Ask anything… "Fix broken tests"
                       ┃
                       ┃  Build · Grok Imagine Video 1.5 Lite xAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                                       tab agents  ctrl+p commands












  ~/w:main                                                                                                      1.19.6)~" },
    PromptScreen{ L"opencode", L"lines", LR"~(












                                                                          ▄
                                         █▀▀█ █▀▀█ █▀▀█ █▀▀▄ █▀▀▀ █▀▀█ █▀▀█ █▀▀█
                                         █  █ █  █ █▀▀▀ █  █ █    █  █ █  █ █▀▀▀
                                         ▀▀▀▀ █▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀

                                           /update to upgrade to OpenCode 2.0

                       ┃
                       ┃  [Pasted ~4 lines]
                       ┃
                       ┃  Build · Grok Imagine Video 1.5 Lite xAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                                       tab agents  ctrl+p commands












  ~/w:main                                                                                                      1.19.6)~" },
    PromptScreen{ L"opencode", L"long", LR"~(










                                                                          ▄
                                         █▀▀█ █▀▀█ █▀▀█ █▀▀▄ █▀▀▀ █▀▀█ █▀▀█ █▀▀█
                                         █  █ █  █ █▀▀▀ █  █ █    █  █ █  █ █▀▀▀
                                         ▀▀▀▀ █▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀

                                           /update to upgrade to OpenCode 2.0

                       ┃
                       ┃  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
                       ┃  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
                       ┃  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
                       ┃  xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
                       ┃  xxxxxxxxxxxxxxxxxxxx end
                       ┃
                       ┃  Build · Grok Imagine Video 1.5 Lite xAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                                       tab agents  ctrl+p commands










  ~/w:main                                                                                                      1.19.6)~" },
    PromptScreen{ L"opencode", L"paste", LR"~(












                                                                          ▄
                                         █▀▀█ █▀▀█ █▀▀█ █▀▀▄ █▀▀▀ █▀▀█ █▀▀█ █▀▀█
                                         █  █ █  █ █▀▀▀ █  █ █    █  █ █  █ █▀▀▀
                                         ▀▀▀▀ █▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀

                                           /update to upgrade to OpenCode 2.0

                       ┃
                       ┃  see [Pasted ~30 lines]  tail
                       ┃
                       ┃  Build · Grok Imagine Video 1.5 Lite xAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                                       tab agents  ctrl+p commands












  ~/w:main                                                                                                      1.19.6)~" },
    PromptScreen{ L"opencode", L"tall", LR"~(






                                                                          ▄
                                         █▀▀█ █▀▀█ █▀▀█ █▀▀▄ █▀▀▀ █▀▀█ █▀▀█ █▀▀█
                                         █  █ █  █ █▀▀▀ █  █ █    █  █ █  █ █▀▀▀
                                         ▀▀▀▀ █▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀

                                           /update to upgrade to OpenCode 2.0

                       ┃
                       ┃  tall0175 tall0176 tall0177 tall0178 tall0179 tall0180 tall0181
                       ┃  tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188
                       ┃  tall0189 tall0190 tall0191 tall0192 tall0193 tall0194 tall0195
                       ┃  tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202
                       ┃  tall0203 tall0204 tall0205 tall0206 tall0207 tall0208 tall0209
                       ┃  tall0210 tall0211 tall0212 tall0213 tall0214 tall0215 tall0216
                       ┃  tall0217 tall0218 tall0219 tall0220 tall0221 tall0222 tall0223
                       ┃  tall0224 tall0225 tall0226 tall0227 tall0228 tall0229 tall0230
                       ┃  tall0231 tall0232 tall0233 tall0234 tall0235 tall0236 tall0237
                       ┃  tall0238 tall0239 tall0240 tall0241 tall0242 tall0243 tall0244
                       ┃  tall0245 tall0246 tall0247 tall0248 tall0249 tall0250 tall0251
                       ┃  tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258
                       ┃  tall0259
                       ┃
                       ┃  Build · Grok Imagine Video 1.5 Lite xAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                                       tab agents  ctrl+p commands






  ~/w:main                                                                                                      1.19.6)~" },
    PromptScreen{ L"opencode", L"typed", LR"~(












                                                                          ▄
                                         █▀▀█ █▀▀█ █▀▀█ █▀▀▄ █▀▀▀ █▀▀█ █▀▀█ █▀▀█
                                         █  █ █  █ █▀▀▀ █  █ █    █  █ █  █ █▀▀▀
                                         ▀▀▀▀ █▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀

                                           /update to upgrade to OpenCode 2.0

                       ┃
                       ┃  zebra draft
                       ┃
                       ┃  Build · Grok Imagine Video 1.5 Lite xAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                                       tab agents  ctrl+p commands












  ~/w:main                                                                                                      1.19.6)~" },
    PromptScreen{ L"opencode", L"wrap", LR"~(









                                                                          ▄
                                         █▀▀█ █▀▀█ █▀▀█ █▀▀▄ █▀▀▀ █▀▀█ █▀▀█ █▀▀█
                                         █  █ █  █ █▀▀▀ █  █ █    █  █ █  █ █▀▀▀
                                         ▀▀▀▀ █▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀ ▀▀▀▀

                                           /update to upgrade to OpenCode 2.0

                       ┃
                       ┃  zebra word000 word001 word002 word003 word004 word005 word006 word007
                       ┃  word008 word009 word010 word011 word012 word013 word014 word015
                       ┃  word016 word017 word018 word019 word020 word021 word022 word023
                       ┃  word024 word025 word026 word027 word028 word029 word030 word031
                       ┃  word032 word033 word034 word035 word036 word037 word038 word039
                       ┃  word040 word041 word042 word043 word044
                       ┃
                       ┃  Build · Grok Imagine Video 1.5 Lite xAI
                       ╹▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
                                                                       tab agents  ctrl+p commands










  ~/w:main                                                                                                      1.19.6)~" },
    PromptScreen{ L"pi", L"empty", LR"~(
 ▀▀█  v1.0.4
 █▀ █ escape interrupt · ctrl+c/ctrl+d clear/exit · / commands · ! bash · ctrl+o more
 Press ctrl+o to show full startup help and loaded resources.

 Pi can explain its own features and look up its docs. Ask it how to use or extend Pi.


────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Update Available
 New version 1.12.0 is available. Run pi update
 Changelog: https://pi.dev/changelog
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────






















────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────

────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
~/w (main)
0.0%/1.0M (auto)                                                                    (anthropic) claude-opus-4-8 • medium)~" },
    PromptScreen{ L"pi", L"lines", LR"~(
 ▀▀█  v1.0.4
 █▀ █ escape interrupt · ctrl+c/ctrl+d clear/exit · / commands · ! bash · ctrl+o more
 Press ctrl+o to show full startup help and loaded resources.

 Pi can explain its own features and look up its docs. Ask it how to use or extend Pi.


────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Update Available
 New version 1.12.0 is available. Run pi update
 Changelog: https://pi.dev/changelog
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────



















────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
zebra one
  indented two

four
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
~/w (main)
0.0%/1.0M (auto)                                                                    (anthropic) claude-opus-4-8 • medium)~" },
    PromptScreen{ L"pi", L"long", LR"~(
 ▀▀█  v1.0.4
 █▀ █ escape interrupt · ctrl+c/ctrl+d clear/exit · / commands · ! bash · ctrl+o more
 Press ctrl+o to show full startup help and loaded resources.

 Pi can explain its own features and look up its docs. Ask it how to use or extend Pi.


────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Update Available
 New version 1.12.0 is available. Run pi update
 Changelog: https://pi.dev/changelog
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────




















────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
~/w (main)
0.0%/1.0M (auto)                                                                    (anthropic) claude-opus-4-8 • medium)~" },
    PromptScreen{ L"pi", L"paste", LR"~(
 ▀▀█  v1.0.4
 █▀ █ escape interrupt · ctrl+c/ctrl+d clear/exit · / commands · ! bash · ctrl+o more
 Press ctrl+o to show full startup help and loaded resources.

 Pi can explain its own features and look up its docs. Ask it how to use or extend Pi.


────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Update Available
 New version 1.12.0 is available. Run pi update
 Changelog: https://pi.dev/changelog
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────






















────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
see [paste #1 +30 lines] tail
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
~/w (main)
0.0%/1.0M (auto)                                                                    (anthropic) claude-opus-4-8 • medium)~" },
    PromptScreen{ L"pi", L"tall", LR"~(
 ▀▀█  v1.0.4
 █▀ █ escape interrupt · ctrl+c/ctrl+d clear/exit · / commands · ! bash · ctrl+o more
 Press ctrl+o to show full startup help and loaded resources.

 Pi can explain its own features and look up its docs. Ask it how to use or extend Pi.


────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Update Available
 New version 1.12.0 is available. Run pi update
 Changelog: https://pi.dev/changelog
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────











─────────────────────────────────────────────────────── ↑ 8 more ───────────────────────────────────────────────────────
tall0104 tall0105 tall0106 tall0107 tall0108 tall0109 tall0110 tall0111 tall0112 tall0113 tall0114 tall0115 tall0116
tall0117 tall0118 tall0119 tall0120 tall0121 tall0122 tall0123 tall0124 tall0125 tall0126 tall0127 tall0128 tall0129
tall0130 tall0131 tall0132 tall0133 tall0134 tall0135 tall0136 tall0137 tall0138 tall0139 tall0140 tall0141 tall0142
tall0143 tall0144 tall0145 tall0146 tall0147 tall0148 tall0149 tall0150 tall0151 tall0152 tall0153 tall0154 tall0155
tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162 tall0163 tall0164 tall0165 tall0166 tall0167 tall0168
tall0169 tall0170 tall0171 tall0172 tall0173 tall0174 tall0175 tall0176 tall0177 tall0178 tall0179 tall0180 tall0181
tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188 tall0189 tall0190 tall0191 tall0192 tall0193 tall0194
tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203 tall0204 tall0205 tall0206 tall0207
tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215 tall0216 tall0217 tall0218 tall0219 tall0220
tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227 tall0228 tall0229 tall0230 tall0231 tall0232 tall0233
tall0234 tall0235 tall0236 tall0237 tall0238 tall0239 tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246
tall0247 tall0248 tall0249 tall0250 tall0251 tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
~/w (main)
0.0%/1.0M (auto)                                                                    (anthropic) claude-opus-4-8 • medium)~" },
    PromptScreen{ L"pi", L"typed", LR"~(
 ▀▀█  v1.0.4
 █▀ █ escape interrupt · ctrl+c/ctrl+d clear/exit · / commands · ! bash · ctrl+o more
 Press ctrl+o to show full startup help and loaded resources.

 Pi can explain its own features and look up its docs. Ask it how to use or extend Pi.


────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Update Available
 New version 1.12.0 is available. Run pi update
 Changelog: https://pi.dev/changelog
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────






















────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
zebra draft
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
~/w (main)
0.0%/1.0M (auto)                                                                    (anthropic) claude-opus-4-8 • medium)~" },
    PromptScreen{ L"pi", L"wrap", LR"~(
 ▀▀█  v1.0.4
 █▀ █ escape interrupt · ctrl+c/ctrl+d clear/exit · / commands · ! bash · ctrl+o more
 Press ctrl+o to show full startup help and loaded resources.

 Pi can explain its own features and look up its docs. Ask it how to use or extend Pi.


────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
 Update Available
 New version 1.12.0 is available. Run pi update
 Changelog: https://pi.dev/changelog
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────



















────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012 word013
word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026 word027
word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040 word041
word042 word043 word044
────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
~/w (main)
0.0%/1.0M (auto)                                                                    (anthropic) claude-opus-4-8 • medium)~" },
    PromptScreen{ L"qwen", L"empty", LR"~(
   ▄▄▄▄▄▄  ▄▄     ▄▄ ▄▄▄▄▄▄▄ ▄▄▄    ▄▄   ┌──────────────────────────────────────────────────────────┐
  ██╔═══██╗██║    ██║██╔════╝████╗  ██║  │ >_ Qwen Code (v0.33.1)                                   │
  ██║   ██║██║ █╗ ██║█████╗  ██╔██╗ ██║  │                                                          │
  ██║▄▄ ██║██║███╗██║██╔══╝  ██║╚██╗██║  │ API Key | fake (/model to change)                        │
  ╚██████╔╝╚███╔███╔╝███████╗██║ ╚████║  │ ~/w                                                      │
   ╚══▀▀═╝  ╚══╝╚══╝ ╚══════╝╚═╝  ╚═══╝  └──────────────────────────────────────────────────────────┘

  Tips: Add a QWEN.md file to give Qwen Code persistent project context.
  ●
       An LLM classifier evaluates each tool call — safe actions auto-approve,
       risky ones are blocked. Exit: Shift+Tab or /approval-mode default.
  ●























  ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  >   Type your message or @path/to/file
  ──────────────────────────────────────────────────────────────────────────────── Auto mode (shift + tab to cycle) ──
  ➜ w · git:(main) · fake)~" },
    PromptScreen{ L"qwen", L"lines", LR"~(
   ▄▄▄▄▄▄  ▄▄     ▄▄ ▄▄▄▄▄▄▄ ▄▄▄    ▄▄   ┌──────────────────────────────────────────────────────────┐
  ██╔═══██╗██║    ██║██╔════╝████╗  ██║  │ >_ Qwen Code (v0.33.1)                                   │
  ██║   ██║██║ █╗ ██║█████╗  ██╔██╗ ██║  │                                                          │
  ██║▄▄ ██║██║███╗██║██╔══╝  ██║╚██╗██║  │ API Key | fake (/model to change)                        │
  ╚██████╔╝╚███╔███╔╝███████╗██║ ╚████║  │ ~/w                                                      │
   ╚══▀▀═╝  ╚══╝╚══╝ ╚══════╝╚═╝  ╚═══╝  └──────────────────────────────────────────────────────────┘

  Tips: Add a QWEN.md file to give Qwen Code persistent project context.
  ●
       An LLM classifier evaluates each tool call — safe actions auto-approve,
       risky ones are blocked. Exit: Shift+Tab or /approval-mode default.
  ●




















  ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  > zebra one
      indented two

    four
  ──────────────────────────────────────────────────────────────────────────────── Auto mode (shift + tab to cycle) ──
  ➜ w · git:(main) · fake)~" },
    PromptScreen{ L"qwen", L"long", LR"~(
   ▄▄▄▄▄▄  ▄▄     ▄▄ ▄▄▄▄▄▄▄ ▄▄▄    ▄▄   ┌──────────────────────────────────────────────────────────┐
  ██╔═══██╗██║    ██║██╔════╝████╗  ██║  │ >_ Qwen Code (v0.33.1)                                   │
  ██║   ██║██║ █╗ ██║█████╗  ██╔██╗ ██║  │                                                          │
  ██║▄▄ ██║██║███╗██║██╔══╝  ██║╚██╗██║  │ API Key | fake (/model to change)                        │
  ╚██████╔╝╚███╔███╔╝███████╗██║ ╚████║  │ ~/w                                                      │
   ╚══▀▀═╝  ╚══╝╚══╝ ╚══════╝╚═╝  ╚═══╝  └──────────────────────────────────────────────────────────┘

  Tips: Add a QWEN.md file to give Qwen Code persistent project context.
  ●
       An LLM classifier evaluates each tool call — safe actions auto-approve,
       risky ones are blocked. Exit: Shift+Tab or /approval-mode default.
  ●





















  ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  > xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
    xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
    xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx end
  ──────────────────────────────────────────────────────────────────────────────── Auto mode (shift + tab to cycle) ──
  ➜ w · git:(main) · fake)~" },
    PromptScreen{ L"qwen", L"paste", LR"~(
   ▄▄▄▄▄▄  ▄▄     ▄▄ ▄▄▄▄▄▄▄ ▄▄▄    ▄▄   ┌──────────────────────────────────────────────────────────┐
  ██╔═══██╗██║    ██║██╔════╝████╗  ██║  │ >_ Qwen Code (v0.33.1)                                   │
  ██║   ██║██║ █╗ ██║█████╗  ██╔██╗ ██║  │                                                          │
  ██║▄▄ ██║██║███╗██║██╔══╝  ██║╚██╗██║  │ API Key | fake (/model to change)                        │
  ╚██████╔╝╚███╔███╔╝███████╗██║ ╚████║  │ ~/w                                                      │
   ╚══▀▀═╝  ╚══╝╚══╝ ╚══════╝╚═╝  ╚═══╝  └──────────────────────────────────────────────────────────┘

  Tips: Add a QWEN.md file to give Qwen Code persistent project context.
  ●
       An LLM classifier evaluates each tool call — safe actions auto-approve,
       risky ones are blocked. Exit: Shift+Tab or /approval-mode default.
  ●























  ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  > see [Pasted Content 409 chars] tail
  ──────────────────────────────────────────────────────────────────────────────── Auto mode (shift + tab to cycle) ──
  ➜ w · git:(main) · fake)~" },
    PromptScreen{ L"qwen", L"tall", LR"~(
   ▄▄▄▄▄▄  ▄▄     ▄▄ ▄▄▄▄▄▄▄ ▄▄▄    ▄▄   ┌──────────────────────────────────────────────────────────┐
  ██╔═══██╗██║    ██║██╔════╝████╗  ██║  │ >_ Qwen Code (v0.33.1)                                   │
  ██║   ██║██║ █╗ ██║█████╗  ██╔██╗ ██║  │                                                          │
  ██║▄▄ ██║██║███╗██║██╔══╝  ██║╚██╗██║  │ API Key | fake (/model to change)                        │
  ╚██████╔╝╚███╔███╔╝███████╗██║ ╚████║  │ ~/w                                                      │
   ╚══▀▀═╝  ╚══╝╚══╝ ╚══════╝╚═╝  ╚═══╝  └──────────────────────────────────────────────────────────┘

  Tips: Add a QWEN.md file to give Qwen Code persistent project context.
  ●
       An LLM classifier evaluates each tool call — safe actions auto-approve,
       risky ones are blocked. Exit: Shift+Tab or /approval-mode default.
  ●














  ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  > tall0144 tall0145 tall0146 tall0147 tall0148 tall0149 tall0150 tall0151 tall0152 tall0153 tall0154 tall0155
    tall0156 tall0157 tall0158 tall0159 tall0160 tall0161 tall0162 tall0163 tall0164 tall0165 tall0166 tall0167
    tall0168 tall0169 tall0170 tall0171 tall0172 tall0173 tall0174 tall0175 tall0176 tall0177 tall0178 tall0179
    tall0180 tall0181 tall0182 tall0183 tall0184 tall0185 tall0186 tall0187 tall0188 tall0189 tall0190 tall0191
    tall0192 tall0193 tall0194 tall0195 tall0196 tall0197 tall0198 tall0199 tall0200 tall0201 tall0202 tall0203
    tall0204 tall0205 tall0206 tall0207 tall0208 tall0209 tall0210 tall0211 tall0212 tall0213 tall0214 tall0215
    tall0216 tall0217 tall0218 tall0219 tall0220 tall0221 tall0222 tall0223 tall0224 tall0225 tall0226 tall0227
    tall0228 tall0229 tall0230 tall0231 tall0232 tall0233 tall0234 tall0235 tall0236 tall0237 tall0238 tall0239
    tall0240 tall0241 tall0242 tall0243 tall0244 tall0245 tall0246 tall0247 tall0248 tall0249 tall0250 tall0251
    tall0252 tall0253 tall0254 tall0255 tall0256 tall0257 tall0258 tall0259
  ──────────────────────────────────────────────────────────────────────────────── Auto mode (shift + tab to cycle) ──
  ➜ w · git:(main) · fake)~" },
    PromptScreen{ L"qwen", L"typed", LR"~(
   ▄▄▄▄▄▄  ▄▄     ▄▄ ▄▄▄▄▄▄▄ ▄▄▄    ▄▄   ┌──────────────────────────────────────────────────────────┐
  ██╔═══██╗██║    ██║██╔════╝████╗  ██║  │ >_ Qwen Code (v0.33.1)                                   │
  ██║   ██║██║ █╗ ██║█████╗  ██╔██╗ ██║  │                                                          │
  ██║▄▄ ██║██║███╗██║██╔══╝  ██║╚██╗██║  │ API Key | fake (/model to change)                        │
  ╚██████╔╝╚███╔███╔╝███████╗██║ ╚████║  │ ~/w                                                      │
   ╚══▀▀═╝  ╚══╝╚══╝ ╚══════╝╚═╝  ╚═══╝  └──────────────────────────────────────────────────────────┘

  Tips: Add a QWEN.md file to give Qwen Code persistent project context.
  ●
       An LLM classifier evaluates each tool call — safe actions auto-approve,
       risky ones are blocked. Exit: Shift+Tab or /approval-mode default.
  ●























  ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  > zebra draft
  ──────────────────────────────────────────────────────────────────────────────── Auto mode (shift + tab to cycle) ──
  ➜ w · git:(main) · fake)~" },
    PromptScreen{ L"qwen", L"wrap", LR"~(
   ▄▄▄▄▄▄  ▄▄     ▄▄ ▄▄▄▄▄▄▄ ▄▄▄    ▄▄   ┌──────────────────────────────────────────────────────────┐
  ██╔═══██╗██║    ██║██╔════╝████╗  ██║  │ >_ Qwen Code (v0.33.1)                                   │
  ██║   ██║██║ █╗ ██║█████╗  ██╔██╗ ██║  │                                                          │
  ██║▄▄ ██║██║███╗██║██╔══╝  ██║╚██╗██║  │ API Key | fake (/model to change)                        │
  ╚██████╔╝╚███╔███╔╝███████╗██║ ╚████║  │ ~/w                                                      │
   ╚══▀▀═╝  ╚══╝╚══╝ ╚══════╝╚═╝  ╚═══╝  └──────────────────────────────────────────────────────────┘

  Tips: Add a QWEN.md file to give Qwen Code persistent project context.
  ●
       An LLM classifier evaluates each tool call — safe actions auto-approve,
       risky ones are blocked. Exit: Shift+Tab or /approval-mode default.
  ●




















  ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
  > zebra word000 word001 word002 word003 word004 word005 word006 word007 word008 word009 word010 word011 word012
    word013 word014 word015 word016 word017 word018 word019 word020 word021 word022 word023 word024 word025 word026
    word027 word028 word029 word030 word031 word032 word033 word034 word035 word036 word037 word038 word039 word040
    word041 word042 word043 word044
  ──────────────────────────────────────────────────────────────────────────────── Auto mode (shift + tab to cycle) ──
  ➜ w · git:(main) · fake)~" },
};
// clang-format on
