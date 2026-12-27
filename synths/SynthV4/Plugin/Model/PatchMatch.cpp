#include "PatchMatch.h"
#include "TargetAudio.h"

namespace ssv4 {

PatchMatch::PatchMatch(TargetSound& target, PatchGlide& glide, PresetManager& presets, NeuralFlow& flow, const juce::File& modelFolder)
    : target_(target), glide_(glide), presets_(presets), flow_(flow) {
    const auto reason = PatchModel::read(modelFolder, spec_);
    usable_ = reason.isEmpty();
    if (usable_) flow_.reset();
    else flow_.setNoModel(reason.toStdString());
    target_.addChangeListener(this);
}

PatchMatch::~PatchMatch() {
    target_.removeChangeListener(this);
    if (stop_ != nullptr) *stop_ = true;
    pool_.removeAllJobs(true, 20000);
    cancelPendingUpdate();
}

void PatchMatch::setWatched(bool on) {
    watched_ = on;
    if (!on) cancel();
}

bool PatchMatch::canTryAgain() const { return usable_ && !flow_.running() && !target_.loading() && target_.error().isEmpty() && target_.data() != nullptr; }

void PatchMatch::again() { if (canTryAgain()) start(); }

void PatchMatch::cancel() {
    if (stop_ != nullptr) *std::exchange(stop_, nullptr) = true;
    ++ticket_;
    result_.reset();
    problem_ = {};
    if (usable_) flow_.reset();
}

void PatchMatch::changeListenerCallback(juce::ChangeBroadcaster*) {
    if (target_.loading() || target_.data() == nullptr || target_.error().isNotEmpty()) {
        cancel();
        if (!target_.loading()) seen_ = target_.data();
    } else if (target_.data() != seen_) {
        seen_ = target_.data();
        if (watched_ && usable_) start();
    }
}

void PatchMatch::start() {
    cancel();
    patches_ = glide_.departures();
    flow_.begin();
    stop_ = std::make_shared<std::atomic<bool>>(false);
    pool_.addJob([this, stop = stop_, ticket = ticket_, data = target_.data(), spec = spec_, seed = (std::uint64_t) juce::Random::getSystemRandom().nextInt64()] {
        if (*stop) return;
        const auto begun = juce::Time::getMillisecondCounterHiRes();
        News news;
        news.ticket = ticket;
        const auto prepared = prepareTarget(data->mono, data->rate, spec.sampleRate, spec.samples, spec.peakDb);
        if (prepared.sound.empty()) {
            news.problem = "This sound is silent";
            return tell(std::move(news));
        }
        try {
            if (model_ == nullptr) model_ = PatchModel::open(spec);
        } catch (const std::exception& e) {
            juce::Logger::writeToLog(juce::String("SynthV4 model: ") + e.what());
            news.noModel = "The model files cannot be opened";
            return tell(std::move(news));
        }
        try {
            Result r;
            r.note = spec.playable(data->note);
            r.skipped = prepared.skipped;
            auto found = model_->search(prepared.sound, r.note, PatchModel::noise(spec, seed), PatchModel::kNoteSeed, [&](PatchModel::Stage stage, int step) {
                News progress;
                progress.ticket = ticket;
                progress.stage = stage;
                progress.step = step;
                tell(std::move(progress));
            }, *stop);
            if (!found) return;
            r.found = std::move(*found);
            r.took = (juce::Time::getMillisecondCounterHiRes() - begun) * 0.001;
            news.result = std::move(r);
        } catch (const std::exception& e) {
            juce::Logger::writeToLog(juce::String("SynthV4 search: ") + e.what());
            news.problem = "The search failed";
        }
        tell(std::move(news));
    });
}

void PatchMatch::tell(News news) {
    {
        const juce::ScopedLock lock(lock_);
        news_ = std::move(news);
    }
    triggerAsyncUpdate();
}

void PatchMatch::update() {
    if ((flow_.running() || result_) && glide_.departures() != patches_) cancel();
}

void PatchMatch::handleAsyncUpdate() {
    std::optional<News> news;
    {
        const juce::ScopedLock lock(lock_);
        news.swap(news_);
    }
    update();
    if (!news || news->ticket != ticket_ || !flow_.running()) return;
    if (news->result) return apply(std::move(*news->result));
    if (news->noModel.isNotEmpty()) {
        usable_ = false;
        flow_.setNoModel(news->noModel.toStdString());
    } else if (news->problem.isNotEmpty()) {
        problem_ = news->problem;
        flow_.reset();
    } else if (news->stage == PatchModel::Stage::deciding) flow_.setStep(news->step, spec_.steps());
    else if (news->stage == PatchModel::Stage::playing) flow_.setPlaying(PatchModel::kCandidates);
}

void PatchMatch::apply(Result r) {
    const auto& patch = r.found.candidates[r.found.best].patch;
    flow_.finish(r.found.agreement);
    glide_.go(glide_.depart(PatchGlide::Source::model), patch);
    patches_ = glide_.departures();
    presets_.announce("Match: " + target_.data()->name.upToLastOccurrenceOf(".", false, false), patch);
    result_ = std::move(r);
}

} // namespace ssv4
