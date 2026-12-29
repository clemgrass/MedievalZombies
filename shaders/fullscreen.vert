#version 460

// Un triángulo que cubre toda la imagen, sin vértices en memoria: se dibuja con
// vkCmdDraw(3, 1, 0, 0), y cada posición sale del número del vértice.
//
//   vértice  gl_Position
//   0        (-1, -1)     la esquina de la imagen
//   1        (-1,  3)     se sale por abajo (en Vulkan, +Y es hacia abajo)
//   2        ( 3, -1)     se sale por la derecha
//
// En ese orden, el triángulo queda de frente: antihorario en la imagen, como las mallas. Lo
// que se sale se recorta. Un triángulo y no dos: con dos, los píxeles de la diagonal se
// calculan dos veces, porque la GPU trabaja en bloques de 2×2.
void main() {
    vec2 corner = vec2(gl_VertexIndex & 2, (gl_VertexIndex << 1) & 2);
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
