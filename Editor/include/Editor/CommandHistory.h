#pragma once
#pragma once
#include <functional>
#include <memory>
#include <vector>

class ICommand {
public:
    virtual ~ICommand() = default;
    virtual void Execute() = 0;
    virtual void Undo() = 0;
};

class LambdaCommand : public ICommand {
public:
    LambdaCommand(std::function<void()> doFn, std::function<void()> undoFn)
        : m_Do(std::move(doFn)), m_Undo(std::move(undoFn)) {}
    void Execute() override { m_Do(); }
    void Undo() override { m_Undo(); }
private:
    std::function<void()> m_Do, m_Undo;
};

class CommandHistory {
public:
    void Execute(std::unique_ptr<ICommand> cmd) {
        cmd->Execute();
        m_Undo.push_back(std::move(cmd));
        m_Redo.clear();
        if (m_Undo.size() > 100) m_Undo.erase(m_Undo.begin());
    }
    void Undo() {
        if (m_Undo.empty()) return;
        m_Undo.back()->Undo();
        m_Redo.push_back(std::move(m_Undo.back()));
        m_Undo.pop_back();
    }
    void Redo() {
        if (m_Redo.empty()) return;
        m_Redo.back()->Execute();
        m_Undo.push_back(std::move(m_Redo.back()));
        m_Redo.pop_back();
    }
    bool CanUndo() const { return !m_Undo.empty(); }
    bool CanRedo() const { return !m_Redo.empty(); }
    void Clear() { m_Undo.clear(); m_Redo.clear(); }
private:
    std::vector<std::unique_ptr<ICommand>> m_Undo, m_Redo;
};