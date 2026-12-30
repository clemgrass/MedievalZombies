#version 460

// Una luz mínima, para ver la forma: una dirección fija y un solo color.
//
// Es half-Lambert (Mitchell, McTaggart y Green, "Shading in Valve's Source Engine", SIGGRAPH
// 2006), sin elevar al cuadrado: lleva el coseno de [-1, 1] a [0, 1]. Con Lambert, todas las
// caras de espaldas a la luz quedan igual de oscuras y la forma se pierde.

layout(location = 0) in vec3 in_normal;

layout(location = 0) out vec4 out_color;

// Hacia la luz, de largo 1. Sus tres componentes son distintos, así que las seis caras de un cubo
// tienen seis tonos: los tests saben por el tono qué cara ven.
const vec3 to_light = vec3(4.0, 8.0, 1.0) / 9.0;
// En lineal: al escribir en una imagen sRGB, la GPU lo convierte.
const vec3 base_color = vec3(0.6);

void main() {
    // Al interpolar entre vértices, la normal se acorta.
    float light = dot(normalize(in_normal), to_light) * 0.5 + 0.5;
    out_color = vec4(base_color * light, 1.0);
}
