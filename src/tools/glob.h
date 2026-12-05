#pragma once
#include "base/str.h"

bool Glob_Match(StrView pattern, StrView path, bool caseInsensitive);
bool Glob_MatchChecked(StrView pattern, StrView path, bool caseInsensitive,
                       bool* matched);
