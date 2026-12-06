#version 330

// Depth-only shadow mapping pass
// The target framebuffer (spotShadowBuffer) only has a depth attachment (0 color textures).
// OpenGL's hardware rasterizer automatically writes the fragment's depth value
// (gl_FragCoord.z) into the depth buffer, with zero extra runtime overhead.

void main()
{
    // Depth is written automatically to the bound depth buffer attachment
}
