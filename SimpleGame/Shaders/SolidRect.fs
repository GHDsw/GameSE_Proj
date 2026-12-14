#version 330
in vec4 v_Color;
flat in int v_Ground;
in vec3 v_GroundPosition;
layout(location = 0) out vec4 FragColor;
uniform int u_FadePass;
uniform vec2 u_FadeCenter;
// Window depth, inner radius, outer radius, and minimum opacity for the legacy landscape.
uniform vec4 u_Fade;
uniform sampler2D u_GroundTexture;

vec4 shadeGround(vec4 base)
{
    // Material IDs follow Renderer::GroundMaterial.
    const int meadow = 1, scrub = 2, earth = 3, paving = 4;
    const int rockX = 5, rockZ = 6, trailX = 8, trailZ = 9;
    vec2 world = v_GroundPosition.xy;
    bool cliff = v_Ground == rockX || v_Ground == rockZ;
    vec2 coordinates = cliff ? vec2(v_Ground == rockX ? world.x : world.y, v_GroundPosition.z) : world;
    vec4 sampleDetail = texture(u_GroundTexture, coordinates / 16.0);
    float patch = texture(u_GroundTexture, world.yx / 128.0).g - 0.5;
    float detail = sampleDetail.g;
    float strength = 0.26;
    if (v_Ground == meadow || v_Ground == scrub)
    {
        float dry = smoothstep(-0.10, 0.17, patch);
        float amount = (v_Ground == meadow ? 0.44 : 0.64) * dry;
        base.rgb = mix(base.rgb, base.rgb * vec3(1.28, 1.03, 0.71), amount);
        detail = mix(sampleDetail.r, sampleDetail.g, amount);
        strength = 0.42;
    }
    else if (v_Ground == paving)
    {
        detail = sampleDetail.b;
        strength = 0.44;
    }
    else if (cliff)
    {
        detail = sampleDetail.a;
        strength = 0.36;
    }
    else if (v_Ground > earth)
    {
        strength = 0.32;
        if (v_Ground == trailX || v_Ground == trailZ)
        {
            float across = v_Ground == trailX ? world.y : world.x;
            float along = v_Ground == trailX ? world.x : world.y;
            float distanceFromCenter = abs(mod(across, 32.0) - 16.0);
            float junction = smoothstep(1.9, 2.6, abs(mod(along, 32.0) - 16.0));
            float shoulder = smoothstep(1.45, 2.02, distanceFromCenter + (sampleDetail.r - 0.5) * 0.4) * junction;
            base.a *= 1.0 - 0.88 * shoulder;
        }
    }
    base.rgb *= 1.0 + strength * (detail - 0.5) + patch * 0.21;
    return base;
}

void main()
{
    if (v_Color.a < 0.01) discard;
    FragColor = v_Ground == 0 ? v_Color : shadeGround(v_Color);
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
