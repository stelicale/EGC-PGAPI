#version 330

// In a depth-only shadow mapping pass, we do NOT need to write any color (RGB).
// The framebuffer only has a depth attachment (fboProcShadow).

void main()
{
    // Depth is written automatically to the bound depth buffer attachment
}
