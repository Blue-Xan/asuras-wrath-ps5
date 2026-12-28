// SPDX-License-Identifier: GPL-3.0-only
#include "install_assistant.h"

#include <string>
#include <utility>

namespace asura {

using recomp::shell::Question;

std::optional<Question> InstallAssistant::NextQuestion() {
  if (installer_.busy())
    return std::nullopt;
  if (auto question = AskToCleanUp(installer_.TakeFinishedSources()))
    return question;
  return OfferNewAddOns();
}

std::optional<Question> InstallAssistant::AskToCleanUp(std::vector<InstallSource> sources) {
  std::erase_if(sources,
                [&](const InstallSource& source) { return !library_.IsInstalled(source); });
  if (sources.empty())
    return std::nullopt;
  Question question{
      .title = sources.size() == 1 ? sources.front().name + " is installed" : "Installed",
      .text =
          "The files below are not needed to play any more. Choose what to delete from the "
          "console. This can't be undone, so keep what you have no other copy of.",
      .accept_label = "Delete ticked files",
      .decline_label = "Keep all"};
  for (const InstallSource& source : sources)
    question.options.push_back({source.name, FormatBytes(double(source.size)), true});
  question.on_accept = [this, sources = std::move(sources)](const std::vector<bool>& ticked) {
    std::vector<std::filesystem::path> unwanted;
    for (size_t i = 0; i < sources.size(); ++i) {
      if (ticked[i])
        unwanted.push_back(sources[i].path);
    }
    installer_.DeleteSources(unwanted);
  };
  return question;
}

std::optional<Question> InstallAssistant::OfferNewAddOns() {
  const auto now = std::chrono::steady_clock::now();
  if (add_ons_offered_ || now < next_search_)
    return std::nullopt;
  next_search_ = now + std::chrono::seconds(2);
  if (!library_.HasGame())
    return std::nullopt;
  const auto sources = library_.ReadyToInstall();
  if (sources.empty())
    return std::nullopt;
  add_ons_offered_ = true;
  Question question{.title = sources.size() == 1 ? "An add-on was found" : "Add-ons were found",
                    .text = "In the install folder, ready to install:",
                    .accept_label = "Install",
                    .decline_label = "Not now",
                    .on_accept = [this](const auto&) { installer_.InstallEverything(); }};
  for (const InstallSource& source : sources)
    question.text += "\n" + source.name;
  return question;
}

}  // namespace asura
