#include "Document.h"

namespace zoe
{
namespace { constexpr size_t maxUndo = 100; }

Document::Document()
    : bank (std::make_shared<const Bank> (factoryBanks().front().bank)),
      name (factoryBanks().front().name)
{
}

Document::Snapshot Document::snapshot() const
{
    const juce::ScopedLock guard (lock);
    return bank;
}

juce::String Document::bankName() const
{
    const juce::ScopedLock guard (lock);
    return name;
}

bool Document::canUndo() const
{
    const juce::ScopedLock guard (lock);
    return ! past.empty();
}

bool Document::canRedo() const
{
    const juce::ScopedLock guard (lock);
    return ! future.empty();
}

void Document::set (Snapshot next)
{
    {
        const juce::ScopedLock guard (lock);
        bank = std::move (next);
        if (onPublish)
            onPublish (*bank);
    }
    sendChangeMessage();
}

void Document::replace (const Bank& next, const juce::String& newName, bool undoable)
{
    if (undoable)
        beginGesture();
    {
        const juce::ScopedLock guard (lock);
        name = newName;
        if (! undoable)
        {
            past.clear();
            future.clear();
        }
    }
    set (std::make_shared<const Bank> (next));
}

void Document::beginGesture()
{
    const juce::ScopedLock guard (lock);
    future.clear();
    if (! past.empty() && *past.back() == *bank)
        return;
    past.push_back (bank);
    if (past.size() > maxUndo)
        past.erase (past.begin());
}

void Document::edit (const std::function<void (Bank&)>& change)
{
    auto next = std::make_shared<Bank> (*snapshot());
    change (*next);
    set (std::move (next));
}

void Document::travel (std::vector<Snapshot>& from, std::vector<Snapshot>& to)
{
    Snapshot target;
    {
        const juce::ScopedLock guard (lock);
        while (! from.empty() && *from.back() == *bank) // a gesture that changed nothing
            from.pop_back();
        if (from.empty())
            return;
        target = from.back();
        from.pop_back();
        to.push_back (bank);
    }
    set (std::move (target));
}
}
