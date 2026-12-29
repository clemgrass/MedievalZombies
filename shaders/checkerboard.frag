#version 460

// Un tablero de ajedrez con casillas de un píxel: el patrón para revisar cómo se agranda la
// imagen. Si todos los píxeles se agrandan igual, todas las casillas miden lo mismo; si no,
// se ven franjas.

layout(location = 0) out vec4 out_color;

// En lineal: al escribir en una imagen sRGB, la GPU los convierte.
const vec3 dark = vec3(0.02, 0.03, 0.05);
const vec3 light = vec3(0.60, 0.60, 0.55);

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    bool is_light = ((pixel.x + pixel.y) & 1) == 0;
    out_color = vec4(is_light ? light : dark, 1.0);
}
