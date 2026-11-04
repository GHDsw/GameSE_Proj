#version 330

in vec3 a_Position;
in vec3 a_Color;
out vec3 v_Color;
uniform vec4 u_Trans;
uniform vec2 u_DepthTransform;

void main()
{
	vec4 newPosition;
	newPosition.xy = a_Position.xy*u_Trans.w + u_Trans.xy;
	newPosition.z = a_Position.z * u_DepthTransform.x + u_DepthTransform.y;
	newPosition.w= 1;
	gl_Position = newPosition;
    v_Color = a_Color;
}
