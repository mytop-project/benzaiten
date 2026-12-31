// SPDX-License-Identifier: GPL-3.0-or-later
// CEF sub-process (renderer, GPU, utility) for Benzaiten's Blink core.
#include "include/cef_app.h"

int main(int argc, char *argv[])
{
    CefMainArgs args(argc, argv);
    return CefExecuteProcess(args, nullptr, nullptr);
}
