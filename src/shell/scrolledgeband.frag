// SPDX-License-Identifier: BSD-3-Clause
#version 440

// Shows the blurred cells over the strip: faded out towards the page (soft) or as they are
// (uniform), and dithered, see ScrollEdgeBlur.qml.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // where the strip lies in the cells' texture
    vec2 cellOrigin;
    vec2 cellSpan;
    // the part of the strip from the screen edge that is opaque; 1: all of it
    float solid;
    // 1: the screen edge is at the top of the strip, 0: at its bottom
    float atTop;
};
layout(binding = 1) uniform sampler2D source;

void main()
{
    float fromEdge = mix(1.0 - qt_TexCoord0.y, qt_TexCoord0.y, atTop);
    float alpha = solid >= 1.0
            ? 1.0 : smoothstep(0.0, 1.0, (1.0 - fromEdge) / (1.0 - solid));
    vec3 color = texture(source, cellOrigin + qt_TexCoord0 * cellSpan).rgb;
    // Half a step of an 8 bit channel to either side (interleaved gradient noise): the
    // blur of a thin line is weaker than one step, and rounded it would be a band that
    // comes and goes over the whole width.
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    color += (noise - 0.5) / 255.0;
    fragColor = vec4(color, 1.0) * alpha * qt_Opacity;
}
