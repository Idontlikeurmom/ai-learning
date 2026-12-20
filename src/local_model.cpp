// Transformer forward pass and weight layout adapted from karpathy/llama2.c
// (350e04fe35433e6d2941dce5a1f53308f87058eb), MIT; see models/LICENSE-MIT.txt.
#include "local_model.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
constexpr int dim = 64, hidden = 172, layers = 5, heads = 8, kvHeads = 4, vocab = 512, context = 512;
constexpr int kv = dim * kvHeads / heads;
constexpr std::size_t weightCount = vocab * dim + layers * (2 * dim + 2 * dim * dim + 2 * kv * dim
                                   + 3 * hidden * dim) + dim + context * (dim / heads);
struct Config {
    int dim, hidden_dim, n_layers, n_heads, n_kv_heads, vocab_size, seq_len;
};
struct TransformerWeights {
    float *token_embedding_table, *rms_att_weight, *rms_ffn_weight, *wq, *wk, *wv, *wo;
    float *w1, *w2, *w3, *rms_final_weight, *wcls;
};
struct RunState {
    float x[dim], xb[dim], xb2[dim], hb[hidden], hb2[hidden], q[dim], *k, *v;
    float att[heads * context], logits[vocab], key_cache[layers * context * kv], value_cache[layers * context * kv];
};
struct Transformer {
    Config config{dim, hidden, layers, heads, kvHeads, vocab, context};
    TransformerWeights weights{};
    RunState state{};
};

void assignWeights(TransformerWeights *w, Config* p, float* ptr) {
    int head_size = p->dim / p->n_heads;
    // make sure the multiplications below are done in 64bit to fit the parameter counts of 13B+ models
    unsigned long long n_layers = p->n_layers;
    w->token_embedding_table = ptr;
    ptr += p->vocab_size * p->dim;
    w->rms_att_weight = ptr;
    ptr += n_layers * p->dim;
    w->wq = ptr;
    ptr += n_layers * p->dim * (p->n_heads * head_size);
    w->wk = ptr;
    ptr += n_layers * p->dim * (p->n_kv_heads * head_size);
    w->wv = ptr;
    ptr += n_layers * p->dim * (p->n_kv_heads * head_size);
    w->wo = ptr;
    ptr += n_layers * (p->n_heads * head_size) * p->dim;
    w->rms_ffn_weight = ptr;
    ptr += n_layers * p->dim;
    w->w1 = ptr;
    ptr += n_layers * p->dim * p->hidden_dim;
    w->w2 = ptr;
    ptr += n_layers * p->hidden_dim * p->dim;
    w->w3 = ptr;
    ptr += n_layers * p->dim * p->hidden_dim;
    w->rms_final_weight = ptr;
    ptr += p->dim;
    ptr += p->seq_len * head_size / 2; // skip what used to be freq_cis_real (for RoPE)
    ptr += p->seq_len * head_size / 2; // skip what used to be freq_cis_imag (for RoPE)
    w->wcls = w->token_embedding_table;
}

void rmsnorm(float* o, float* x, float* weight, int size) {
    // calculate sum of squares
    float ss = 0.0f;
    for (int j = 0; j < size; j++) {
        ss += x[j] * x[j];
    }
    ss /= size;
    ss += 1e-5f;
    ss = 1.0f / sqrtf(ss);
    // normalize and scale
    for (int j = 0; j < size; j++) {
        o[j] = weight[j] * (ss * x[j]);
    }
}

void softmax(float* x, int size) {
    // find max value (for numerical stability)
    float max_val = x[0];
    for (int i = 1; i < size; i++) {
        if (x[i] > max_val) {
            max_val = x[i];
        }
    }
    // exp and sum
    float sum = 0.0f;
    for (int i = 0; i < size; i++) {
        x[i] = expf(x[i] - max_val);
        sum += x[i];
    }
    // normalize
    for (int i = 0; i < size; i++) {
        x[i] /= sum;
    }
}

void matmul(float* xout, float* x, float* w, int n, int d) {
    // W (d,n) @ x (n,) -> xout (d,)
    // by far the most amount of time is spent inside this little function
    int i;
    for (i = 0; i < d; i++) {
        float val = 0.0f;
        for (int j = 0; j < n; j++) {
            val += w[i * n + j] * x[j];
        }
        xout[i] = val;
    }
}

float* forward(Transformer* transformer, int token, int pos) {

    // a few convenience variables
    Config* p = &transformer->config;
    TransformerWeights* w = &transformer->weights;
    RunState* s = &transformer->state;
    float *x = s->x;
    int dim = p->dim;
    int kv_dim = (p->dim * p->n_kv_heads) / p->n_heads;
    int kv_mul = p->n_heads / p->n_kv_heads; // integer multiplier of the kv sharing in multiquery
    int hidden_dim =  p->hidden_dim;
    int head_size = dim / p->n_heads;

    // copy the token embedding into x
    float* content_row = w->token_embedding_table + token * dim;
    memcpy(x, content_row, dim*sizeof(*x));

    // forward all the layers
    for (int l = 0; l < p->n_layers; l++) {

        // attention rmsnorm
        rmsnorm(s->xb, x, w->rms_att_weight + l*dim, dim);

        // key and value point to the kv cache
        int loff = l * p->seq_len * kv_dim; // kv cache layer offset for convenience
        s->k = s->key_cache + loff + pos * kv_dim;
        s->v = s->value_cache + loff + pos * kv_dim;

        // qkv matmuls for this position
        matmul(s->q, s->xb, w->wq + l*dim*dim, dim, dim);
        matmul(s->k, s->xb, w->wk + l*dim*kv_dim, dim, kv_dim);
        matmul(s->v, s->xb, w->wv + l*dim*kv_dim, dim, kv_dim);

        // RoPE relative positional encoding: complex-valued rotate q and k in each head
        for (int i = 0; i < dim; i+=2) {
            int head_dim = i % head_size;
            float freq = 1.0f / powf(10000.0f, head_dim / (float)head_size);
            float val = pos * freq;
            float fcr = cosf(val);
            float fci = sinf(val);
            int rotn = i < kv_dim ? 2 : 1; // how many vectors? 2 = q & k, 1 = q only
            for (int v = 0; v < rotn; v++) {
                float* vec = v == 0 ? s->q : s->k; // the vector to rotate (query or key)
                float v0 = vec[i];
                float v1 = vec[i+1];
                vec[i]   = v0 * fcr - v1 * fci;
                vec[i+1] = v0 * fci + v1 * fcr;
            }
        }

        // multihead attention. iterate over all heads
        int h;
        for (h = 0; h < p->n_heads; h++) {
            // get the query vector for this head
            float* q = s->q + h * head_size;
            // attention scores for this head
            float* att = s->att + h * p->seq_len;
            // iterate over all timesteps, including the current one
            for (int t = 0; t <= pos; t++) {
                // get the key vector for this head and at this timestep
                float* k = s->key_cache + loff + t * kv_dim + (h / kv_mul) * head_size;
                // calculate the attention score as the dot product of q and k
                float score = 0.0f;
                for (int i = 0; i < head_size; i++) {
                    score += q[i] * k[i];
                }
                score /= sqrtf(head_size);
                // save the score to the attention buffer
                att[t] = score;
            }

            // softmax the scores to get attention weights, from 0..pos inclusively
            softmax(att, pos + 1);

            // weighted sum of the values, store back into xb
            float* xb = s->xb + h * head_size;
            memset(xb, 0, head_size * sizeof(float));
            for (int t = 0; t <= pos; t++) {
                // get the value vector for this head and at this timestep
                float* v = s->value_cache + loff + t * kv_dim + (h / kv_mul) * head_size;
                // get the attention weight for this timestep
                float a = att[t];
                // accumulate the weighted value into xb
                for (int i = 0; i < head_size; i++) {
                    xb[i] += a * v[i];
                }
            }
        }

        // final matmul to get the output of the attention
        matmul(s->xb2, s->xb, w->wo + l*dim*dim, dim, dim);

        // residual connection back into x
        for (int i = 0; i < dim; i++) {
            x[i] += s->xb2[i];
        }

        // ffn rmsnorm
        rmsnorm(s->xb, x, w->rms_ffn_weight + l*dim, dim);

        // Now for FFN in PyTorch we have: self.w2(F.silu(self.w1(x)) * self.w3(x))
        // first calculate self.w1(x) and self.w3(x)
        matmul(s->hb, s->xb, w->w1 + l*dim*hidden_dim, dim, hidden_dim);
        matmul(s->hb2, s->xb, w->w3 + l*dim*hidden_dim, dim, hidden_dim);

        // SwiGLU non-linearity
        for (int i = 0; i < hidden_dim; i++) {
            float val = s->hb[i];
            // silu(x)=x*σ(x), where σ(x) is the logistic sigmoid
            val *= (1.0f / (1.0f + expf(-val)));
            // elementwise multiply with w3(x)
            val *= s->hb2[i];
            s->hb[i] = val;
        }

        // final matmul to get the output of the ffn
        matmul(s->xb, s->hb, w->w2 + l*dim*hidden_dim, hidden_dim, dim);

        // residual connection
        for (int i = 0; i < dim; i++) {
            x[i] += s->xb[i];
        }
    }

    // final rmsnorm
    rmsnorm(x, x, w->rms_final_weight, dim);

    // classifier into logits
    matmul(s->logits, x, w->wcls, p->dim, p->vocab_size);
    return s->logits;
}

// Tokenized with the pinned TinyStories tok512 vocabulary. The model can
// score these English options only; no free text is generated or executed.
const std::array<std::vector<int>, 3> prompts{{
    {1, 291, 262, 421, 369, 394, 261, 280, 414, 271, 269, 263, 377}, // The slime saw a coin and went
    {1, 291, 262, 421, 369, 278, 347, 355, 261, 420, 277, 264, 269, 263, 377}, // The slime looked around and went
    {1, 291, 262, 421, 369, 394, 261, 400, 304, 269, 263, 377} // The slime saw a door and went
}};
const std::array<std::vector<int>, 4> completions{{
    {297, 304, 413, 415, 426}, {262, 408, 415, 426}, {382, 356, 426}, {344, 412, 356, 426}
}}; // north, south, west, east

float likelihood(Transformer& model, const std::vector<int>& prompt, const std::vector<int>& completion) {
    int position = 0;
    float* logits = nullptr;
    for (int token : prompt) logits = forward(&model, token, position++);
    float total = 0;
    for (int token : completion) {
        softmax(logits, vocab);
        total += std::log(logits[token]);
        logits = forward(&model, token, position++);
    }
    return total / float(completion.size());
}
} // namespace

Preferences loadLocalPreferences(const std::filesystem::path& checkpoint) {
    static_assert(sizeof(float) == 4, "TinyStories requires 32-bit floats");
    std::ifstream file(checkpoint, std::ios::binary);
    const std::array<std::int32_t, 7> expected{dim, hidden, layers, heads, kvHeads, vocab, context};
    std::array<std::int32_t, 7> header{};
    std::vector<float> weights(weightCount);
    if (!file.read(reinterpret_cast<char*>(header.data()), sizeof(header)) || header != expected ||
        !file.read(reinterpret_cast<char*>(weights.data()), weights.size() * sizeof(float)) ||
        file.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Missing or incompatible model. Keep the models folder next to MazeStudio.exe.");

    auto model = std::make_unique<Transformer>();
    assignWeights(&model->weights, &model->config, weights.data());
    Preferences result{};
    for (std::size_t goal = 0; goal < prompts.size(); ++goal) {
        for (std::size_t direction = 0; direction < completions.size(); ++direction) {
            const float score = likelihood(*model, prompts[goal], completions[direction]);
            if (!std::isfinite(score)) throw std::runtime_error("The TinyStories checkpoint produced an invalid score.");
            result[goal][direction] = score;
        }
        float lo = result[goal][0], hi = lo;
        for (float score : result[goal]) { if (score < lo) lo = score; if (score > hi) hi = score; }
        if (hi > lo) for (float& score : result[goal]) score = (score - lo) / (hi - lo);
        else result[goal].fill(0);
    }
    return result;
}
