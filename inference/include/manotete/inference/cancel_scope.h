#ifndef MANOTETE_INFERENCE_CANCEL_SCOPE_H
#define MANOTETE_INFERENCE_CANCEL_SCOPE_H

namespace manotete::inference {
/// Keeps the load's cancellation check installed for the whole scope.
class cancel_scope {
  public:
    /// @param callback Cancellation predicate installed for this scope.
    /// @param userdata Opaque context passed back to the predicate.
    explicit cancel_scope(bool (*callback)(void *), void *userdata);

    cancel_scope(const cancel_scope &) = delete;
    cancel_scope(cancel_scope &&) = delete;
    cancel_scope &operator=(const cancel_scope &) = delete;
    cancel_scope &operator=(cancel_scope &&) = delete;

    ~cancel_scope();
};
} // namespace manotete::inference

#endif // MANOTETE_INFERENCE_CANCEL_SCOPE_H
