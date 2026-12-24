#ifndef MANOTETE_ENGINE_ONLINE_CURL_RUNTIME_H
#define MANOTETE_ENGINE_ONLINE_CURL_RUNTIME_H

namespace manotete::engine::online {
/// Process-wide curl runtime: one global init whose outcome every client
/// records, so a failed init never reaches an uninitialized transfer.
class curl_runtime {
  public:
    static const curl_runtime &instance();

    ~curl_runtime() = default;

    curl_runtime(const curl_runtime &) = delete;
    curl_runtime &operator=(const curl_runtime &) = delete;
    curl_runtime(curl_runtime &&) = delete;
    curl_runtime &operator=(curl_runtime &&) = delete;

    /// Whether curl_global_init succeeded; the constructor freezes this value.
    /// @return True when libcurl was initialized.
    [[nodiscard]] bool initialized() const;

  private:
    curl_runtime();

    // initialized freezes the one global-init outcome: only the constructor
    // writes it; every later user only reads it and no second instance is ever
    // built.
    bool initialized_;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_CURL_RUNTIME_H
