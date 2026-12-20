#pragma once
#include "drums/models.h"
#include "drums/models_analog.h"
#include "drums/models_fm.h"
#include "drums/models_modal.h"
#include "drums/models_perc.h"

// One drum voice: every model by value (all small), the active one ticks. Allocation-free.
namespace volt::drums {

class DrumVoice {
 public:
  void trigger(int model, const HitParams& h) {
    model_ = model < 0 ? 0 : (model >= kModelCount ? kModelCount - 1 : model);
    active_ = true;
    switch (model_) {
      case kKick808: kick808_.start(h); break;
      case kKick909: kick909_.start(h); break;
      case kSnareAnalog: snareA_.start(h); break;
      case kTomAnalog: tomA_.start(h); break;
      case kClap: clap_.start(h); break;
      case kMetal: metal_.start(h); break;
      case kCowbell: cowbell_.start(h); break;
      case kRim: rim_.start(h); break;
      case kFm: fm_.start(h); break;
      case kModalDrum: modal_.start(h); break;
      case kModalSnare: modalSnare_.start(h); break;
      case kCymbal: cymbal_.start(h); break;
      case kPandeiro: pandeiro_.start(h); break;
      case kChocalho: chocalho_.start(h); break;
      case kCuica: cuica_.start(h); break;
    }
  }

  float tick() {
    if (!active_) return 0.0f;
    float x = 0.0f;
    bool done = false;
    switch (model_) {
      case kKick808: x = kick808_.tick(); done = kick808_.done(); break;
      case kKick909: x = kick909_.tick(); done = kick909_.done(); break;
      case kSnareAnalog: x = snareA_.tick(); done = snareA_.done(); break;
      case kTomAnalog: x = tomA_.tick(); done = tomA_.done(); break;
      case kClap: x = clap_.tick(); done = clap_.done(); break;
      case kMetal: x = metal_.tick(); done = metal_.done(); break;
      case kCowbell: x = cowbell_.tick(); done = cowbell_.done(); break;
      case kRim: x = rim_.tick(); done = rim_.done(); break;
      case kFm: x = fm_.tick(); done = fm_.done(); break;
      case kModalDrum: x = modal_.tick(); done = modal_.done(); break;
      case kModalSnare: x = modalSnare_.tick(); done = modalSnare_.done(); break;
      case kCymbal: x = cymbal_.tick(); done = cymbal_.done(); break;
      case kPandeiro: x = pandeiro_.tick(); done = pandeiro_.done(); break;
      case kChocalho: x = chocalho_.tick(); done = chocalho_.done(); break;
      case kCuica: x = cuica_.tick(); done = cuica_.done(); break;
    }
    if (done) active_ = false;
    return x;
  }

  bool active() const { return active_; }
  void kill() { active_ = false; }

 private:
  int model_ = 0;
  bool active_ = false;
  Kick808 kick808_; Kick909 kick909_; SnareAnalog snareA_; TomAnalog tomA_; Clap clap_; Metal metal_; Cowbell cowbell_; Rim rim_;
  FmPerc fm_;
  ModalDrum modal_; ModalSnare modalSnare_; Cymbal cymbal_;
  Pandeiro pandeiro_; Chocalho chocalho_; Cuica cuica_;
};

}  // namespace volt::drums
