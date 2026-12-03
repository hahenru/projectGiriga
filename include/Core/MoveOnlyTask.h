#ifndef GIRIGARA_CORE_MOVE_ONLY_TASK_H
#define GIRIGARA_CORE_MOVE_ONLY_TASK_H

#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

#if defined(__cpp_lib_move_only_function) && __cpp_lib_move_only_function >= 202110L
using MoveOnlyTask = std::move_only_function<void()>;
#else
// 相容 LLVM libc++（Android NDK）尚未提供 std::move_only_function 的輕量型別擦除實作
class MoveOnlyTask {
public:
    MoveOnlyTask() noexcept = default;
    MoveOnlyTask(std::nullptr_t) noexcept {}

    template <typename F>
        requires (!std::is_same_v<std::decay_t<F>, MoveOnlyTask>)
    MoveOnlyTask(F&& fn)
        : m_impl(std::make_unique<Model<std::decay_t<F>>>(std::forward<F>(fn))) {}

    MoveOnlyTask(MoveOnlyTask&&) noexcept = default;
    MoveOnlyTask& operator=(MoveOnlyTask&&) noexcept = default;

    MoveOnlyTask(const MoveOnlyTask&) = delete;
    MoveOnlyTask& operator=(const MoveOnlyTask&) = delete;

    explicit operator bool() const noexcept { return m_impl != nullptr; }

    void operator()() {
        if (m_impl) {
            m_impl->invoke();
        }
    }

private:
    struct Concept {
        virtual ~Concept() = default;
        virtual void invoke() = 0;
    };

    template <typename F>
    struct Model final : Concept {
        F func;
        explicit Model(F&& f) : func(std::move(f)) {}
        explicit Model(const F& f) : func(f) {}
        void invoke() override { func(); }
    };

    std::unique_ptr<Concept> m_impl;
};
#endif

#endif // GIRIGARA_CORE_MOVE_ONLY_TASK_H
