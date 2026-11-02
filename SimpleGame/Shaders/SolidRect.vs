#version 330

in vec3 a_Position;
in float a_Light;
out float v_Light;
uniform bool u_VertexLighting;
uniform vec4 u_Trans;

void main()
{
	vec4 newPosition;
	newPosition.xy = a_Position.xy*u_Trans.w + u_Trans.xy;
	newPosition.z = a_Position.z;
	newPosition.w= 1;
	gl_Position = newPosition;
	v_Light = u_VertexLighting ? a_Light : 1.0;
}
