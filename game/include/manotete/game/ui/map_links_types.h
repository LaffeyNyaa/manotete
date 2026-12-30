#ifndef MANO_GAME_UI_MAP_LINKS_TYPES_H
#define MANO_GAME_UI_MAP_LINKS_TYPES_H

#include <stdbool.h>
#include <stddef.h>

typedef struct mano_map mano_map_t;

/// One axis-aligned card the link router treats as an obstacle or port.
typedef struct mano_link_card {
    float x;
    float y;
    float width;
    float height;
    bool visible;
    bool ghost;
} mano_link_card_t;

/// One adjacency between two cards; `faint` marks an off-storey link.
typedef struct mano_link_request {
    size_t from;
    size_t to;
    bool faint;
} mano_link_request_t;

/// One bend of an orthogonal route.
typedef struct mano_link_anchor {
    float x;
    float y;
} mano_link_anchor_t;

/// An axis-aligned link path. Consecutive points alternate axes.
typedef struct mano_link_route {
    mano_link_anchor_t *points;
    size_t point_count;
    size_t point_capacity;
    bool faint;
} mano_link_route_t;

/// An integer-aligned two-dp-wide rectangle on the links canvas.
typedef struct mano_link_segment {
    int left;
    int top;
    int width;
    int height;
    bool faint;
} mano_link_segment_t;

/// Owned list of link requests.
typedef struct mano_link_request_list {
    mano_link_request_t *items;
    size_t count;
    size_t capacity;
} mano_link_request_list_t;

/// Owned list of rasterized segments.
typedef struct mano_link_segment_list {
    mano_link_segment_t *items;
    size_t count;
    size_t capacity;
} mano_link_segment_list_t;

#endif // MANO_GAME_UI_MAP_LINKS_TYPES_H
