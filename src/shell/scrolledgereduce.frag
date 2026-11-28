// SPDX-License-Identifier: BSD-3-Clause
#version 440

// Reduces the captured strip to cells, see ScrollEdgeBlur.qml. A cell is the mean of
// 2 * box x 2 * box pixels of the source under a tent, and the cells lie `box` pixels
// apart, so every pixel counts in full wherever it is, except within `box` pixels of the
// source's edges, where it counts the less the nearer it is to the edge: what scrolls
// into the strip comes in gradually. Samples are taken where four pixels meet, where
// linear filtering gives their mean. Transparent pixels (premultiplied) count as
// `backdrop`.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // of the result, in cells; the source has (cells + 1) * box pixels
    vec2 cells;
    // an even number, at most maxBox
    float box;
    vec4 backdrop;
};
layout(binding = 1) uniform sampler2D source;

const int maxBox = 16;

void main()
{
    vec2 origin = floor(qt_TexCoord0 * cells) * box;
    vec2 sourceSize = (cells + 1.0) * box;
    int taps = int(box);
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int y = 0; y < maxBox; ++y) {
        if (y >= taps)
            break;
        float rowWeight = 1.0 - abs(float(2 * y + 1) - box) / box;
        for (int x = 0; x < maxBox; ++x) {
            if (x >= taps)
                break;
            float weight = rowWeight * (1.0 - abs(float(2 * x + 1) - box) / box);
            sum += weight * texture(source, (origin + vec2(2 * x + 1, 2 * y + 1)) / sourceSize);
            weights += weight;
        }
    }
    sum /= weights;
    fragColor = vec4(sum.rgb + backdrop.rgb * (1.0 - sum.a), 1.0);
}
