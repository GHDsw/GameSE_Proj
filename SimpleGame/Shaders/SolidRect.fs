#version 330

layout(location=0) out vec4 FragColor;

uniform vec4 u_Color;
uniform bool u_VertexColor;
in vec3 v_Color;

void main()
{
	FragColor = u_VertexColor ? vec4(v_Color, 1.0) : u_Color;
}
