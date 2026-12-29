#include "manotete/game/about/document.h"

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/about/document_format.h"
#include "manotete/game/about/embedded_documents.h"

mano_text_result_t mano_about_format_license(const char *text, size_t size) {
    return mano_about_document_format_license(text, size);
}

mano_text_result_t mano_about_format_markdown(const char *text, size_t size) {
    return mano_about_document_format_markdown(text, size);
}

bool mano_about_embedded_license_present(const char *file, size_t file_size) {
    return mano_about_embedded_documents_contains(file, file_size);
}
