#version 330
in vec4 v_Color;
layout(location = 0) out vec4 FragColor;
uniform int u_FadePass;
uniform vec2 u_FadeCenter;
// Window depth, inner radius, outer radius, and minimum opacity for the legacy landscape.
uniform vec4 u_Fade;

void main()
{
    if (v_Color.a < 0.01) discard;
    FragColor = v_Color;
    if (u_FadePass == 0) return;
    if (u_FadePass == 3)
    {
        FragColor.a *= 0.28;
        return;
    }

    float radius = distance(gl_FragCoord.xy, u_FadeCenter);
    bool foreground = gl_FragCoord.z < u_Fade.x && radius < u_Fade.z;
    if (u_FadePass == 1)
    {
        if (foreground) discard;
    }
    else
    {
        if (!foreground) discard;
        FragColor.a *= mix(u_Fade.w, 1.0, smoothstep(u_Fade.y, u_Fade.z, radius));
    }
}
