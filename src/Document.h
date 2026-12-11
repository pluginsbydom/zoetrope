#pragma once
#include "Model.h"
#include <functional>

namespace zoe
{
// The one owner of the bank being edited. Edit and undo on the message thread; snapshot() and replace() work from any.
// Sends an asynchronous change message after every change.
class Document final : public juce::ChangeBroadcaster
{
public:
    std::function<void (const Bank&)> onPublish; // set once, before use: hands each change to the engine

    Bank snapshot() const;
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
    void set (const Bank&);
    void travel (std::vector<Bank>& from, std::vector<Bank>& to);

    mutable juce::CriticalSection lock;
    Bank bank = factoryBanks().front().bank;
    juce::String name { factoryBanks().front().name };
    std::vector<Bank> past, future;
};
}
