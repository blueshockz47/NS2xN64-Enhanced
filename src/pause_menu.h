// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace ns64 {
enum PauseOption { Resume, States, GameAudio, FpsCounter, ExitGame, PauseCount };
constexpr int pauseMove(int row,bool up) {return (row+(up?PauseCount-1:1))%PauseCount;}
constexpr bool livePauseSetting(int row,bool fault) {return !fault&&(row==GameAudio||row==FpsCounter);}
}
