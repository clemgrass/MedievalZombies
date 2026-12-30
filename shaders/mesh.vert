#version 460

// Una malla estática. Los datos los escribe mz::renderer::mesh_pass, con estos mismos layouts.

// Una vez por frame.
layout(set = 0, binding = 0, std140) uniform camera_block {
    mat4 view_projection;
} camera;

// Uno por objeto.
struct object_data {
    mat4 transform;
};
layout(set = 0, binding = 1, std430) readonly buffer object_block {
    object_data objects[];
};

// Una vez por llamada: qué objeto es.
layout(push_constant) uniform draw_block {
    uint object;
} draw;

// core::mesh_vertex.
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;

layout(location = 0) out vec3 out_normal;

void main() {
    mat4 transform = objects[draw.object].transform;
    gl_Position = camera.view_projection * (transform * vec4(in_position, 1.0));
    // Vale para rotar, trasladar y escalar parejo. Con una escala distinta en cada eje, la normal
    // necesitaría la inversa transpuesta.
    out_normal = mat3(transform) * in_normal;
}
