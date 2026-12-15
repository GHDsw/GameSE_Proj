#version 330
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in int a_Ground;
out vec4 v_Color;
flat out int v_Ground;
out vec3 v_GroundPosition;
uniform bool u_Retained;
uniform vec4 u_View;
uniform vec2 u_Depth;
uniform vec2 u_GroundOrigin;
void main()
{
    vec3 position = a_Position;
    if (u_Retained) {
        position.xy = position.xy * u_View.xy + u_View.zw;
        position.z = position.z * u_Depth.x + u_Depth.y;
    }
    gl_Position = vec4(position, 1.0);
    v_Color = a_Color;
    v_Ground = a_Ground;
    v_GroundPosition = vec3(0.0);
    if (v_Ground != 0)
    {
        // Undo the stored quarter-view projection using the unscaled terrain depth.
        float sum = (a_Position.y + a_Position.z) * (2.0 / 3.0);
        float difference = a_Position.x / 0.8660254;
        v_GroundPosition = vec3(0.5 * (sum + difference) + u_GroundOrigin.x,
            0.5 * (sum - difference) + u_GroundOrigin.y, a_Position.y - 0.5 * sum);
    }
}
