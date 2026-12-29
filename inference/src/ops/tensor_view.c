#include "manotete/inference/ops/tensor_view.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct mano_tensor_view {
    float *data;
    int count;
};

mano_tensor_view_t *mano_tensor_view_create(float *data, int count) {
    mano_tensor_view_t *view = malloc(sizeof(mano_tensor_view_t));

    if (view == NULL) {
        return NULL;
    }

    view->data = data;
    view->count = count;
    return view;
}

void mano_tensor_view_destroy(mano_tensor_view_t *view) { free(view); }

void mano_tensor_view_copy(mano_tensor_view_t *view, const float *src,
                           int count) {
    if (view == NULL || count <= 0) {
        return;
    }

    memcpy(view->data, src, (size_t)count * sizeof(float));
}

void mano_tensor_view_fill(mano_tensor_view_t *view,
                           mano_fill_request_t request) {
    if (view == NULL || request.count <= 0) {
        return;
    }

    for (int i = 0; i < request.count; ++i) {
        view->data[i] = request.value;
    }
}

void mano_tensor_view_add(mano_tensor_view_t *view, mano_pair_inputs_t inputs,
                          int count) {
    if (view == NULL || count <= 0) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        view->data[i] = inputs.a[i] + inputs.b[i];
    }
}

void mano_tensor_view_mul(mano_tensor_view_t *view, mano_pair_inputs_t inputs,
                          int count) {
    if (view == NULL || count <= 0) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        view->data[i] = inputs.a[i] * inputs.b[i];
    }
}

void mano_tensor_view_silu(mano_tensor_view_t *view, const float *x,
                           int count) {
    if (view == NULL || count <= 0) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        const float value = x[i];
        view->data[i] = value / (1.0F + expf(-value));
    }
}

void mano_tensor_view_sigmoid(mano_tensor_view_t *view, const float *x,
                              int count) {
    if (view == NULL || count <= 0) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        view->data[i] = 1.0F / (1.0F + expf(-x[i]));
    }
}

void mano_tensor_view_swiglu(mano_tensor_view_t *view,
                             mano_swiglu_inputs_t inputs, int count) {
    if (view == NULL || count <= 0) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        const float gate = inputs.gate[i];
        view->data[i] = (gate / (1.0F + expf(-gate))) * inputs.up[i];
    }
}

void mano_tensor_view_softmax(mano_tensor_view_t *view, int count) {
    if (view == NULL || count <= 0) {
        return;
    }

    float max = view->data[0];
    double sum = 0.0;

    for (int i = 1; i < count; ++i) {
        if (view->data[i] > max) {
            max = view->data[i];
        }
    }

    for (int i = 0; i < count; ++i) {
        const float e = expf(view->data[i] - max);
        view->data[i] = e;
        sum += (double)e;
    }

    const float inv = (float)(1.0 / sum);

    for (int i = 0; i < count; ++i) {
        view->data[i] *= inv;
    }
}

void mano_tensor_view_rms_norm(mano_tensor_view_t *view,
                               mano_rms_norm_inputs_t inputs,
                               mano_norm_shape_t shape) {
    if (view == NULL || shape.dim <= 0 || shape.rows <= 0) {
        return;
    }

    const int dim = shape.dim;

    for (int r = 0; r < shape.rows; ++r) {
        const float *row = inputs.x + (size_t)r * (size_t)dim;
        float *dst = view->data + (size_t)r * (size_t)dim;
        double sum = 0.0;

        for (int i = 0; i < dim; ++i) {
            sum += (double)(row[i] * row[i]);
        }

        const float mean = (float)(sum / (double)dim);
        const float scale = 1.0F / sqrtf(mean + shape.eps);

        for (int i = 0; i < dim; ++i) {
            dst[i] = row[i] * scale * inputs.weight[i];
        }
    }
}

void mano_tensor_view_layer_norm(mano_tensor_view_t *view,
                                 mano_layer_norm_inputs_t inputs,
                                 mano_norm_shape_t shape) {
    if (view == NULL || shape.dim <= 0 || shape.rows <= 0) {
        return;
    }

    const int dim = shape.dim;

    for (int r = 0; r < shape.rows; ++r) {
        const float *row = inputs.x + (size_t)r * (size_t)dim;
        float *dst = view->data + (size_t)r * (size_t)dim;
        double sum = 0.0;

        for (int i = 0; i < dim; ++i) {
            sum += (double)row[i];
        }

        const float mean = (float)(sum / (double)dim);
        double sum_sq = 0.0;

        for (int i = 0; i < dim; ++i) {
            const float v = row[i] - mean;
            sum_sq += (double)(v * v);
        }

        const float variance = (float)(sum_sq / (double)dim);
        const float scale = 1.0F / sqrtf(variance + shape.eps);

        for (int i = 0; i < dim; ++i) {
            float y = (row[i] - mean) * scale;

            if (inputs.weight != NULL) {
                y *= inputs.weight[i];
            }

            if (inputs.bias != NULL) {
                y += inputs.bias[i];
            }

            dst[i] = y;
        }
    }
}

void mano_tensor_view_split_heads(mano_tensor_view_t *view, const float *src,
                                  mano_head_layout_t layout) {
    if (view == NULL || layout.n_head <= 0 || layout.seq <= 0 ||
        layout.head_dim <= 0) {
        return;
    }

    const size_t head_dim = (size_t)layout.head_dim;
    const size_t seq = (size_t)layout.seq;
    const size_t hidden = (size_t)layout.n_head * head_dim;

    for (int h = 0; h < layout.n_head; ++h) {
        for (int t = 0; t < layout.seq; ++t) {
            const size_t dst_index = ((size_t)h * seq + (size_t)t) * head_dim;
            const size_t src_index = (size_t)t * hidden + (size_t)h * head_dim;

            memcpy(view->data + dst_index, src + src_index,
                   head_dim * sizeof(float));
        }
    }
}

void mano_tensor_view_merge_heads(mano_tensor_view_t *view, const float *src,
                                  mano_head_layout_t layout) {
    if (view == NULL || layout.n_head <= 0 || layout.seq <= 0 ||
        layout.head_dim <= 0) {
        return;
    }

    const size_t head_dim = (size_t)layout.head_dim;
    const size_t seq = (size_t)layout.seq;
    const size_t hidden = (size_t)layout.n_head * head_dim;

    for (int h = 0; h < layout.n_head; ++h) {
        for (int t = 0; t < layout.seq; ++t) {
            const size_t src_index = ((size_t)h * seq + (size_t)t) * head_dim;
            const size_t dst_index = (size_t)t * hidden + (size_t)h * head_dim;

            memcpy(view->data + dst_index, src + src_index,
                   head_dim * sizeof(float));
        }
    }
}
