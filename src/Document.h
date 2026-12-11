#pragma once
#include "Model.h"
#include <functional>

namespace zoe
{
// The one owner of the bank being edited. Edit and undo on the message thread; snapshot() and replace() work from any.
// A bank is about 155 KB, so it never travels by value: each version is an immutable snapshot on the heap.
// Sends an asynchronous change message after every change.
class Document final : public juce::ChangeBroadcaster
{
public:
    using Snapshot = std::shared_ptr<const Bank>;

    Document();
    std::function<void (const Bank&)> onPublish; // set once, before use: hands each change to the engine

    Snapshot snapshot() const;
    juce::String bankName() const;
    void replace (const Bank&, const juce::String& newName, bool undoable); // a whole bank: factory, file or project

    // A drag calls beginGesture() once, then edit() many times. One undo takes the whole gesture back.
    void beginGesture();
    void edit (const std::function<void (Bank&)>&);
    void editOnce (const std::function<void (Bank&)>& change) { beginGesture(); edit (change); }

    bool canUndo() const;
    bool canRedo() const;
    void undo() { travel (past, future); }
    void redo() { travel (future, past); }

private:
    void set (Snapshot);
    void travel (std::vector<Snapshot>& from, std::vector<Snapshot>& to);

    mutable juce::CriticalSection lock;
    Snapshot bank;
    juce::String name;
    std::vector<Snapshot> past, future;
};
}
