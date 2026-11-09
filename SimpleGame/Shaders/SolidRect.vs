#version 330
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
out vec4 v_Color;
uniform bool u_Retained;
uniform vec4 u_View;
uniform vec2 u_Depth;
void main()
{
    vec3 position = a_Position;
    if (u_Retained) {
        position.xy = position.xy * u_View.xy + u_View.zw;
        position.z = position.z * u_Depth.x + u_Depth.y;
    }
    gl_Position = vec4(position, 1.0);
    v_Color = a_Color;
}
