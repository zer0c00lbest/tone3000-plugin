// The default wide-mono behaviour: a mono chain runs two NAM voices and an
// automatic post-chain Spread, while built-in stereo effects keep their
// image through the amps. Turning it off restores the true-mono chain.
#include "chain_test_helpers.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr int kBlock = 128;

void setup(ChainTestProcessor& proc, bool wide) {
  proc.setPlayConfigDetails(2, 2, 48000, kBlock);
  proc.parameters.getParameter("gateEnabled")->setValueNotifyingHost(0.0f);
  if (wide) proc.setMonoAutoStereo(true);
  proc.prepareToPlay(48000, kBlock);
}

void setSpreadPower(ChainTestProcessor& proc, bool on) {
  proc.parameters.getParameter("spreadEnabled")->setValueNotifyingHost(on ? 1.0f : 0.0f);
}

void loadAmp(ChainTestProcessor& proc) {
  juce::ValueTree rig("ChainSnapshot"), left("ChainBlocks");
  left.appendChild(makeNamBlockTree("amp", 1, 101), nullptr);
  rig.appendChild(left, nullptr);
  proc.restoreFromTree(rig);
  ASSERT_TRUE(waitForChainLoaded(proc));
}

std::vector<std::string> slotIds(const ChainTestProcessor& proc) {
  std::vector<std::string> ids;
  const auto state = proc.getChainState(-1);
  if (const auto* items = state["chain"].getArray())
    for (const auto& item : *items) ids.push_back(item["blockId"].toString().toStdString());
  return ids;
}

void setParams(ChainTestProcessor& proc, const std::string& id,
               std::initializer_list<std::pair<const char*, double>> values) {
  for (const auto& [key, value] : values) EXPECT_TRUE(proc.setBlockParam(id, key, value)) << key;
}

float maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b, size_t skip) {
  float result = 0.0f;
  for (size_t i = skip; i < std::min(a.size(), b.size()); ++i)
    result = std::max(result, std::abs(a[i] - b[i]));
  return result;
}

TEST(MonoWideTest, WideMonoRunsTwoVoicesAndDoublesWhileRealMonoStaysMono) {
  for (const bool wide : {false, true}) {
    SCOPED_TRACE(wide ? "wide mono" : "real mono");
    ChainTestProcessor proc;
    setup(proc, wide);
    loadAmp(proc);
    if (wide) setSpreadPower(proc, true);
    EXPECT_EQ(proc.namEngineVoiceCount("amp"), wide ? 2 : 1);
    EXPECT_EQ(static_cast<bool>(proc.getChainState(-1)["monoAutoStereo"]), wide);
    const auto [l, r] = processStereo(proc, makeNoise(48000, 31, 0.1f), kBlock);
    const float diff = settledMaxChannelDiff(l, r, 12000);
    if (wide)
      EXPECT_GT(diff, 0.001f) << "the mono chain output is a Spread stereo image";
    else
      EXPECT_LT(diff, 1.0e-5f) << "Real Mono keeps both output channels identical";
  }
}

TEST(MonoWideTest, SpreadPowerStillControlsTheDoubleInWideMono) {
  for (const bool spreadOn : {false, true}) {
    SCOPED_TRACE(spreadOn ? "Spread on" : "Spread off");
    ChainTestProcessor proc;
    setup(proc, true);
    loadAmp(proc);
    setSpreadPower(proc, spreadOn);
    const auto [l, r] = processStereo(proc, makeNoise(48000, 34, 0.1f), kBlock);
    const float diff = settledMaxChannelDiff(l, r, 12000);
    if (spreadOn)
      EXPECT_GT(diff, 0.001f) << "the normal Spread power adds the double";
    else
      EXPECT_LT(diff, 1.0e-5f) << "with Spread off a plain amp chain stays mono";
  }
}

TEST(MonoWideTest, TurningWideMonoOffRebuildsOneVoiceAndReturnsToMono) {
  ChainTestProcessor proc;
  setup(proc, true);
  loadAmp(proc);
  setSpreadPower(proc, true);
  auto [wideL, wideR] = processStereo(proc, makeNoise(48000, 32, 0.1f), kBlock);
  ASSERT_GT(settledMaxChannelDiff(wideL, wideR, 12000), 0.001f);
  EXPECT_EQ(proc.namEngineVoiceCount("amp"), 2);

  // Real Mono must ignore a spreadEnabled parameter left on (an old preset).
  proc.parameters.getParameter("spreadEnabled")->setValueNotifyingHost(1.0f);
  letAudioGoIdle();
  proc.setMonoAutoStereo(false);
  ASSERT_TRUE(waitForChainLoaded(proc));
  EXPECT_EQ(proc.namEngineVoiceCount("amp"), 1);
  EXPECT_FALSE(static_cast<bool>(proc.getChainState(-1)["monoAutoStereo"]));
  EXPECT_TRUE(static_cast<bool>(proc.getChainState(-1)["realMono"]));
  auto [monoL, monoR] = processStereo(proc, makeNoise(48000, 33, 0.1f), kBlock);
  EXPECT_LT(settledMaxChannelDiff(monoL, monoR, 12000), 1.0e-5f);
}

TEST(MonoWideTest, PingPongSurvivesTheAmpInWideMonoWithSpreadOn) {
  const auto render = [](bool bounce, bool beforeAmp) -> std::pair<std::vector<float>, std::vector<float>> {
    ChainTestProcessor proc;
    setup(proc, true);
    loadAmp(proc);
    setSpreadPower(proc, true);
    const auto id = proc.addEffect(ChainEffect::delay);
    EXPECT_FALSE(id.empty());
    setParams(proc, id, {{"fxTime", 50}, {"fxFeedback", 0.5}, {"fxPingPong", bounce ? 1.0 : 0.0},
                         {"mix", 1.0}});
    if (beforeAmp) {
      auto order = slotIds(proc);
      if (order.size() < 2u) return {};
      std::swap(order[0], order[1]);
      EXPECT_TRUE(proc.reorderChainBlocks(order));
    }
    std::vector<float> phrase(32768);
    const auto note = makeSine(960, 440.0, 0.25f);
    std::copy(note.begin(), note.end(), phrase.begin() + 8192);
    return processStereo(proc, phrase, kBlock);
  };
  for (const bool beforeAmp : {true, false}) {
    SCOPED_TRACE(beforeAmp ? "before the amp" : "after the amp");
    const auto plain = render(false, beforeAmp);
    const auto bounced = render(true, beforeAmp);
    const float leftDiff = maxAbsDiff(plain.first, bounced.first, 8192);
    const float rightDiff = maxAbsDiff(plain.second, bounced.second, 8192);
    EXPECT_GT(std::max(leftDiff, rightDiff), 0.01f)
        << "ping-pong must keep its two-channel repeat pattern through the wide engine and Spread";
  }
}

TEST(MonoWideTest, StereoReverbBeforeTheAmpSurvivesWideMono) {
  const auto render = [](bool wide) -> std::pair<std::vector<float>, std::vector<float>> {
    ChainTestProcessor proc;
    setup(proc, wide);
    loadAmp(proc);
    const auto id = proc.addEffect(ChainEffect::reverb);
    EXPECT_FALSE(id.empty());
    if (wide) setSpreadPower(proc, true);
    setParams(proc, id, {{"fxWidth", 1.0}, {"mix", 1.0}});
    auto order = slotIds(proc);
    if (order.size() < 2u) return {};
    std::swap(order[0], order[1]);
    EXPECT_TRUE(proc.reorderChainBlocks(order));
    return processStereo(proc, makeNoise(48000, 41, 0.1f), kBlock);
  };
  const auto wide = render(true);
  const auto real = render(false);
  EXPECT_GT(settledMaxChannelDiff(wide.first, wide.second, 12000), 0.001f)
      << "the stereo reverb field passes through the two voices";
  EXPECT_LT(settledMaxChannelDiff(real.first, real.second, 12000), 1.0e-5f)
      << "real mono still folds a pre-amp reverb back to mono";
}

TEST(EffectWidthTest, WidthControlMasksTheStereoWetFieldWithoutTouchingTheDry) {
  for (const auto kind : {ChainEffect::delay, ChainEffect::chorus, ChainEffect::flanger,
                          ChainEffect::phaser, ChainEffect::tremolo, ChainEffect::rotary}) {
    SCOPED_TRACE(effectTitle(kind));
    const auto render = [kind](float width) {
      ChainTestProcessor proc;
      setup(proc, false);
      const auto id = proc.addEffect(kind);
      EXPECT_FALSE(id.empty());
      setParams(proc, id, {{"mix", 1.0}, {"fxWidth", width}});
      if (kind == ChainEffect::delay)
        setParams(proc, id, {{"fxTime", 50.0}, {"fxFeedback", 0.45}, {"fxPingPong", 1.0}});
      else
        setParams(proc, id, {{"fxStereo", 180.0}});
      const auto [l, r] = processStereo(proc, makeNoise(48000, 47, 0.1f), kBlock);
      return settledMaxChannelDiff(l, r, 12000);
    };
    const float full = render(1.0f);
    const float collapsed = render(0.0f);
    EXPECT_GT(full, 0.001f) << "full Width leaves the stereo effect intact";
    EXPECT_LT(collapsed, 1.0e-5f) << "Width 0 collapses only the wet side field";
  }
}

}  // namespace
