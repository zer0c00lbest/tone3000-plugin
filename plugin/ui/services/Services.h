// Everything the views share, owned by the editor for its lifetime. Views
// take a `Services&`, subscribe to the stores they need and call their
// actions; nothing here is global, so two editors in one process (two plugin
// instances) never see each other's state.
#pragma once

#include "AudioDeviceStore.h"
#include "AutoMeasure.h"
#include "Banners.h"
#include "BrowserState.h"
#include "ChainStore.h"
#include "ConnectionGate.h"
#include "HintBus.h"
#include "ImageLoader.h"
#include "LocalFiles.h"
#include "MeterStore.h"
#include "MidiMapStore.h"
#include "ModelLoads.h"
#include "Pointer.h"
#include "PresetStore.h"
#include "Toast.h"
#include "T3kConfig.h"
#include "ToneAudition.h"
#include "ToneIdentity.h"
#include "ToneLoadFlow.h"
#include "ToneSession.h"
#include "UiClock.h"
#include "UiPrefs.h"
#include "UpdateCheck.h"
#include "Zoom.h"
#include "backend/Backend.h"

namespace t3k::ui {

// What the window around the root provides (NativeEditor in the plugin, the
// testbed window in the testbed).
class Shell {
public:
  virtual ~Shell() = default;
  // Chrome strips (banner, hint bar) grow the window instead of squishing the
  // core UI; `persistent` is the part remembered for the next session.
  virtual void setExtraContentHeight(int total, int persistent) = 0;
};

class Services {
public:
  // `prefs` outlives the services (the session persists its tokens there,
  // so the editor owns it first). `updateNotice` is the build's
  // T3K_UPDATE_NOTICE unless a shell (the testbed) decides otherwise.
  Services(Backend& b, ToneSession& t, Shell& s, UiPrefs& p, bool updateNotice = config::kUpdateNoticeEnabled)
      : backend(b),
        session(t),
        shell(s),
        prefs(p),
        hints(prefs),
        chain(b, clock),
        meters(b, clock),
        presets(b, chain),
        audioDevice(b),
        banners(audioDevice, prefs),
        midiMap(b),
        autoBalance(b, toast, AutoMeasure::Kind::balance),
        autoAlign(b, toast, AutoMeasure::Kind::align),
        localFiles(chain, toast),
        modelLoads(chain, t),
        identity(chain, t),
        connection(t),
        audition(chain, t, toast),
        loadFlow(chain, connection, t, audition, browser),
        updates(t, prefs, b.pluginVersion(), updateNotice) {
    // Wide mono is a machine-wide preference; apply it when the editor
    // attaches so Mono follows the Real Mono setting in Plugin Settings.
    const bool realMono = p.getBool(UiPrefs::kRealMono, false);
    b.setMonoAutoStereo(!realMono);
    // The standalone's wide-mono default keeps Spread on, now that its power
    // switch is a normal control. Faceplate mirrors the switch into
    // kMonoSpreadOn so turning it off survives restarts; memory-only testbed
    // preferences and DAW hosts keep whatever their saved state says.
    if (!realMono && p.isPersistent() && static_cast<bool>(b.getChainState(-1)["standalone"])) {
      if (auto* spread = b.parameter("spreadEnabled")) {
        const bool wantOn = p.getBool(UiPrefs::kMonoSpreadOn, true);
        if ((spread->getValue() >= 0.5f) != wantOn)
          spread->setValueNotifyingHost(wantOn ? 1.0f : 0.0f);
      }
    }
  }

  Backend& backend;
  ToneSession& session;
  Shell& shell;
  UiPrefs& prefs;
  UiClock clock;  // before the stores and feeds that subscribe to it
  HintBus hints;
  ChainStore chain;
  MeterStore meters;
  PresetStore presets;
  AudioDeviceStore audioDevice;
  BannerStore banners;
  MidiMapStore midiMap;
  Toast toast;
  AutoMeasure autoBalance;
  AutoMeasure autoAlign;
  ImageLoader images;
  BrowserState browser;
  LocalFiles localFiles;
  ModelLoads modelLoads;
  ToneIdentity identity;
  ConnectionGate connection;
  ToneAudition audition;
  ToneLoadFlow loadFlow;
  UpdateCheck updates;
  Zoom zoom;
  Pointer pointer;
};

}  // namespace t3k::ui
