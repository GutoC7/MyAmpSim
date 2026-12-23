#include "UndoHistory.h"
#include "PluginProcessor.h"

UndoHistory::UndoHistory(MyAmpSimAudioProcessor& p) : processor(p)
{
    for (auto* param : processor.getParameters()) {
        param->addListener(this);
        gestureStart.push_back(param->getValue());
    }
}

UndoHistory::~UndoHistory()
{
    for (auto* param : processor.getParameters()) param->removeListener(this);
}

void UndoHistory::perform(const juce::String& name, const std::function<void()>& change)
{
    clearIfNeeded();

    Step step;
    step.name = name;
    step.before = takeSnapshot();
    {
        const juce::ScopedValueSetter<bool> busy(isBusy, true);
        change();
    }
    step.after = takeSnapshot();

    // Undo never touches the looper's transport: it could start recording over your loop
    const auto* loopState = processor.apvts.getParameter("loop_state");
    const auto& before = step.before.values;
    const auto& after = step.after.values;
    for (size_t i = 0; i < before.size(); ++i)
        if (before[i] != after[i] && processor.getParameters()[(int)i] != loopState)
            step.changes.push_back({ (int)i, before[i], after[i] });

    if (step.changes.empty() && step.before.order == step.after.order && step.before.cabinet == step.after.cabinet
        && step.before.midiMap == step.after.midiMap) return;

    step.before.values.clear();
    step.after.values.clear();
    add(std::move(step));
}

void UndoHistory::parameterGestureChanged(int index, bool isStarting)
{
    // Knobs, switches and menus announce when a change starts and ends. MIDI and automation don't.
    if (isBusy || !juce::MessageManager::existsAndIsCurrentThread()) return;

    auto* param = processor.getParameters()[index];
    if (isStarting) {
        gestureStart[(size_t)index] = param->getValue();
        return;
    }

    clearIfNeeded();
    const float before = gestureStart[(size_t)index], after = param->getValue();
    if (before == after) return;

    // Each click of the mouse wheel is a change of its own. Join them, so one undo takes back the whole turn.
    const auto now = juce::Time::getMillisecondCounter();
    if (position > 0 && position == steps.size()) {
        auto& last = steps.back();
        if (last.isGesture && last.changes[0].index == index && last.changes[0].after == before
            && !param->isBoolean() && now - last.time < 700) {
            last.changes[0].after = after;
            last.time = now;
            return;
        }
    }

    Step step;
    step.name = param->getName(100);
    step.changes.push_back({ index, before, after });
    step.time = now;
    step.isGesture = true;
    add(std::move(step));
}

bool UndoHistory::undo()
{
    clearIfNeeded();
    if (position == 0) return false;
    apply(steps[--position], false);
    return true;
}

bool UndoHistory::redo()
{
    clearIfNeeded();
    if (position == steps.size()) return false;
    apply(steps[position++], true);
    return true;
}

juce::String UndoHistory::getUndoName()
{
    clearIfNeeded();
    return position > 0 ? steps[position - 1].name : juce::String();
}

juce::String UndoHistory::getRedoName()
{
    clearIfNeeded();
    return position < steps.size() ? steps[position].name : juce::String();
}

UndoHistory::Snapshot UndoHistory::takeSnapshot() const
{
    Snapshot s;
    static_assert(std::tuple_size_v<decltype(s.order)> == MyAmpSimAudioProcessor::numSlots);
    static_assert(std::tuple_size_v<decltype(s.midiMap)> == std::tuple_size_v<decltype(processor.ccBindings)>);

    for (auto* param : processor.getParameters()) s.values.push_back(param->getValue());
    for (size_t i = 0; i < s.order.size(); ++i) s.order[i] = processor.routingMap[i].load();
    s.cabinet = processor.createCabinetXml()->toString();
    s.preset = processor.currentPreset;
    for (size_t i = 0; i < s.midiMap.size(); ++i) s.midiMap[i] = processor.ccBindings[i].load();
    return s;
}

void UndoHistory::add(Step step)
{
    steps.resize(position); // A new change replaces whatever could be redone
    steps.push_back(std::move(step));
    if (steps.size() > (size_t)maxSteps) steps.erase(steps.begin());
    position = steps.size();
}

void UndoHistory::apply(const Step& step, bool forwards)
{
    const juce::ScopedValueSetter<bool> busy(isBusy, true);

    for (auto& change : step.changes) {
        auto* param = processor.getParameters()[change.index];
        param->beginChangeGesture();
        param->setValueNotifyingHost(forwards ? change.after : change.before);
        param->endChangeGesture();
    }

    if (step.isGesture) return;

    // Only put back what the step changed, so a MIDI mapping you made since then stays
    const auto& from = forwards ? step.before : step.after;
    const auto& to = forwards ? step.after : step.before;
    if (from.order != to.order)
        for (size_t i = 0; i < to.order.size(); ++i) processor.routingMap[i].store(to.order[i]);
    if (from.cabinet != to.cabinet)
        if (auto xml = juce::parseXML(to.cabinet)) processor.applyCabinet(*xml);
    if (from.preset != to.preset) processor.currentPreset = to.preset;
    if (from.midiMap != to.midiMap)
        for (size_t i = 0; i < to.midiMap.size(); ++i) processor.ccBindings[i].store(to.midiMap[i]);
}

void UndoHistory::clearIfNeeded()
{
    if (!shouldClear.exchange(false)) return;
    processor.currentPreset.clear(); // A loaded session does not say which preset it started from
    steps.clear();
    position = 0;
}
