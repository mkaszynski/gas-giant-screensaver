#version 300 es
precision highp float;
uniform vec4 uProbeValues[2];
out vec4 color;
void main(){color=uProbeValues[int(gl_FragCoord.x)];}
