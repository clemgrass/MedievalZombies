#include "mz/slicing/cut.h"

#include "mz/core/zone.h"
#include "mz/slicing/cap.h"
#include "mz/slicing/classify.h"
#include "mz/slicing/section.h"
#include "mz/slicing/split.h"

#include <utility>

namespace mz::slicing {

core::result<mesh_pieces, cut_error> cut_mesh(const sliceable_mesh &mesh, const core::plane &by,
                                              core::arena &out, core::scratch_arenas &scratch) {
    MZ_ZONE();
    const core::scratch_scope temp = scratch.begin(out);
    core::arena &between = temp.memory();

    const signed_distances distances = classify_vertices(mesh, by, between);
    const mesh_section section = find_section(mesh, distances, between, scratch);
    const auto contours = chain_contours(mesh, section, between, scratch);
    if (!contours) {
        return core::unexpected{cut_error{contours.error()}};
    }
    const split_mesh split = split_triangles(mesh, distances, section, between, scratch);
    const section_caps caps = cap_contours(by, section, contours.value(), between, scratch);
    auto pieces = build_pieces(mesh, distances, section, caps, split, out, scratch);
    if (!pieces) {
        return core::unexpected{cut_error{pieces.error()}};
    }
    return std::move(pieces).value();
}

} // namespace mz::slicing
