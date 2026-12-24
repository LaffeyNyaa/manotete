#ifndef MANOTETE_ENGINE_VIDEO_MF_COM_PTR_H
#define MANOTETE_ENGINE_VIDEO_MF_COM_PTR_H

namespace manotete::engine::video::video_detail {
/// Owns one COM reference with Release on scope exit.
template <typename interface_type> class mf_com_ptr {
  public:
    mf_com_ptr() = default;

    ~mf_com_ptr() { reset(); }

    mf_com_ptr(const mf_com_ptr &) = delete;
    mf_com_ptr &operator=(const mf_com_ptr &) = delete;
    mf_com_ptr(mf_com_ptr &&) = delete;
    mf_com_ptr &operator=(mf_com_ptr &&) = delete;

    [[nodiscard]] interface_type *get() const { return pointer_; }

    interface_type **put() {
        reset();
        return &pointer_;
    }

    interface_type *operator->() const { return pointer_; }

    explicit operator bool() const { return pointer_ != nullptr; }

    void reset() {
        if (pointer_ != nullptr) {
            pointer_->Release();
            pointer_ = nullptr;
        }
    }

  private:
    interface_type *pointer_ = nullptr;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_MF_COM_PTR_H
