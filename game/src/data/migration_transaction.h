#ifndef MANOTETE_GAME_DATA_MIGRATION_TRANSACTION_H
#define MANOTETE_GAME_DATA_MIGRATION_TRANSACTION_H

#include <string>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"

namespace manotete::game::data {
class store;

namespace detail {
/// Journals one launch migration: it keeps the library as it was and moves
/// every changed folder through a temporary name, so two entities that swap
/// names, or change only case, never collide on an existing folder and a
/// failure puts both the files and the documents back.
class migration_transaction {
  public:
    /// @param data Store holding the in-memory library and its documents.
    /// @throws std::bad_alloc when copying the library allocates.
    explicit migration_transaction(store &data);

    migration_transaction(const migration_transaction &) = delete;
    migration_transaction &operator=(const migration_transaction &) = delete;
    migration_transaction(migration_transaction &&) = delete;
    migration_transaction &operator=(migration_transaction &&) = delete;

    ~migration_transaction() = default;

    /// Moves one folder to its temporary name and queues the second step.
    /// @param from Stored folder path the move starts from.
    /// @param to Stored folder path the commit lands on.
    /// @return True when the first step succeeded; false leaves the folder in
    /// place and queues nothing.
    /// @throws std::bad_alloc when recording the move allocates.
    bool stage_folder(const std::string &from, const std::string &to);

    /// Lands every staged folder on its final path; false when one step fails,
    /// which leaves the rest for `rollback`.
    /// @return True when every staged folder reached its final path.
    /// @throws std::bad_alloc when an error path allocates.
    bool commit();

    /// Puts every moved folder and every document back the way they were.
    /// @param data Store holding the in-memory library and its documents.
    /// @throws std::exception when a file or directory operation fails.
    void rollback(store &data);

  private:
    struct entry {
        std::string from;
        std::string temporary;
        std::string to;
        bool committed = false;
    };

    /// @throws std::exception when a directory operation fails.
    void rollback_folders();

    std::vector<character> characters_;
    std::vector<map> maps_;
    std::vector<script_document> scripts_;
    std::vector<entry> items_;
};
} // namespace detail
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_MIGRATION_TRANSACTION_H
