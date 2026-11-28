// SPDX-License-Identifier: BSD-3-Clause
#version 440

// One direction of a Gaussian blur over the cells of scrolledgereduce.frag.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // from one cell to the next, in texture coordinates
    vec2 cellStep;
    // in cells, at most a third of `radius`
    float sigma;
};
layout(binding = 1) uniform sampler2D source;

const int radius = 12;

void main()
{
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int i = -radius; i <= radius; ++i) {
        float weight = exp(-0.5 * float(i * i) / (sigma * sigma));
        sum += weight * texture(source, qt_TexCoord0 + float(i) * cellStep);
        weights += weight;
    }
    fragColor = sum / weights;
}
