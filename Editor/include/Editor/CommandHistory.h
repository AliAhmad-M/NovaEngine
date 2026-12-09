#pragma once
#pragma once
#include <functional>
#include <memory>
#include <vector>

/**
 * @brief Interface for an undoable editor command.
 */
class ICommand {
public:
    /**
     * @brief Destroys the command.
     */
    virtual ~ICommand() = default;

    /**
     * @brief Executes the command.
     */
    virtual void Execute() = 0;

    /**
     * @brief Reverts the command.
     */
    virtual void Undo() = 0;
};

/**
 * @brief Command implementation backed by callable do/undo functions.
 */
class LambdaCommand : public ICommand {
public:
    /**
     * @brief Constructs a lambda-backed command.
     * @param doFn Function executed when the command runs or is redone.
     * @param undoFn Function executed when the command is undone.
     */
    LambdaCommand(std::function<void()> doFn, std::function<void()> undoFn)
        : m_Do(std::move(doFn)), m_Undo(std::move(undoFn)) {}

    /**
     * @brief Executes the stored do function.
     */
    void Execute() override { m_Do(); }

    /**
     * @brief Executes the stored undo function.
     */
    void Undo() override { m_Undo(); }

private:
    std::function<void()> m_Do, m_Undo;
};

/**
 * @brief Stores executed commands and provides undo/redo navigation.
 */
class CommandHistory {
public:
    /**
     * @brief Executes a command and records it in the undo stack.
     * @param cmd Command to execute and own.
     */
    void Execute(std::unique_ptr<ICommand> cmd) {
        cmd->Execute();
        m_Undo.push_back(std::move(cmd));
        m_Redo.clear();
        if (m_Undo.size() > 100) m_Undo.erase(m_Undo.begin());
    }

    /**
     * @brief Undoes the most recently executed command.
     */
    void Undo() {
        if (m_Undo.empty()) return;
        m_Undo.back()->Undo();
        m_Redo.push_back(std::move(m_Undo.back()));
        m_Undo.pop_back();
    }

    /**
     * @brief Redoes the most recently undone command.
     */
    void Redo() {
        if (m_Redo.empty()) return;
        m_Redo.back()->Execute();
        m_Undo.push_back(std::move(m_Redo.back()));
        m_Redo.pop_back();
    }

    /**
     * @brief Checks whether an undo operation is available.
     * @return True when at least one command can be undone.
     */
    bool CanUndo() const { return !m_Undo.empty(); }

    /**
     * @brief Checks whether a redo operation is available.
     * @return True when at least one command can be redone.
     */
    bool CanRedo() const { return !m_Redo.empty(); }

    /**
     * @brief Clears both undo and redo stacks.
     */
    void Clear() { m_Undo.clear(); m_Redo.clear(); }

private:
    std::vector<std::unique_ptr<ICommand>> m_Undo, m_Redo;
};