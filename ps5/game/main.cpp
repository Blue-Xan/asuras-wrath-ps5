// SPDX-License-Identifier: GPL-3.0-only
#include "title_app.h"

#ifdef ASURA_DEVELOPER_BUILD
#include "developer_tools.h"
#endif

int main() {
#ifdef ASURA_DEVELOPER_BUILD
  asura::developer::EnableFrameCaptures("/data/asura/captures");
  asura::developer::ReadEnvironmentFile("/data/asura/env.txt");
#endif
  asura::TitleApp().Run();
}
