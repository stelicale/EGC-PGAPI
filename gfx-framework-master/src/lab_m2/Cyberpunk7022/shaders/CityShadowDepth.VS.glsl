#version 330

// World-Scale Depth Map Generation
//
// Projects static and dynamic city meshes (cars, billboards, poles) into
// light clip space using standard Model, View, and Projection matrices.

layout(location = 0) in vec3 v_position;

uniform mat4 Model;      // Object world transform matrix
uniform mat4 View;       // Light's view matrix (camera placed at the light source)
uniform mat4 Projection; // Light's projection matrix (ortho for moon, perspective for headlights)

void main()
{
    // Transform vertex from local object space -> world space -> light clip space
    gl_Position = Projection * View * Model * vec4(v_position, 1.0);
}
