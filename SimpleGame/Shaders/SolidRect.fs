#version 330
in vec4 v_Color;
layout(location = 0) out vec4 FragColor;
void main() { if (v_Color.a < 0.01) discard; FragColor = v_Color; }
