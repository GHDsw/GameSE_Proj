#version 330
in vec4 v_Color;
layout(location = 0) out vec4 FragColor;
uniform int u_FadePass;
uniform vec2 u_FadeCenter;
// Window depth, inner radius, outer radius, and minimum opacity.
uniform vec4 u_Fade;
uniform vec2 u_Depth;
uniform float u_FadePlayerScale;

// Invert the quarter-view projection for the player's two upright boxes.
// The minimum valid x+z on the ray gives the front surface at this pixel.
float playerFrontDepth(vec2 projected, float halfWidth, float lowHeight, float highHeight)
{
    float difference = abs(projected.x) / 0.8660254;
    float nearSum = max(-2.0 * halfWidth + difference, 2.0 * (projected.y - highHeight));
    float farSum = min(2.0 * halfWidth - difference, 2.0 * (projected.y - lowHeight));
    if (nearSum > farSum) return 0.0;
    return u_Fade.x + (1.5 * nearSum - projected.y) * u_Depth.x * 0.5;
}

void main()
{
    if (v_Color.a < 0.01) discard;
    FragColor = v_Color;
    if (u_FadePass == 0) return;

    float radius = distance(gl_FragCoord.xy, u_FadeCenter);
    float frontDepth = u_Fade.x;
    if (u_FadePlayerScale > 0.0 && radius < u_Fade.z)
    {
        vec2 projected = (gl_FragCoord.xy - u_FadeCenter) / u_FadePlayerScale + vec2(0.0, 0.95);
        float body = playerFrontDepth(projected, 0.50, 0.05, 1.46);
        float head = playerFrontDepth(projected, 0.34, 1.34, 1.98);
        frontDepth = body > 0.0 && head > 0.0 ? min(body, head) : max(body, head);
    }
    bool foreground = gl_FragCoord.z < frontDepth && radius < u_Fade.z;
    if (u_FadePass == 1) {
        if (foreground) discard;
    } else {
        if (!foreground) discard;
        FragColor.a *= mix(u_Fade.w, 1.0, smoothstep(u_Fade.y, u_Fade.z, radius));
    }
}
