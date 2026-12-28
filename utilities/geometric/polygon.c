#include "polygon.h"

double get_face_distance(face *restrict surface, const ray *pixel_ray) {
  polygon *cloud = surface->cloud;
  vector vertex_a = cloud->vertices[surface->indices_vertex[0]];
  vector vertex_b = cloud->vertices[surface->indices_vertex[1]];
  vector vertex_c = cloud->vertices[surface->indices_vertex[2]];

  return get_triangle_distance(vertex_a, sub_vector(vertex_b, vertex_a), sub_vector(vertex_c, vertex_a), pixel_ray);
}

geometry_surface get_face_surface(face *restrict surface, vector point) {
  polygon *cloud = surface->cloud;
  vector vertex_a = cloud->vertices[surface->indices_vertex[0]];
  vector vertex_b = cloud->vertices[surface->indices_vertex[1]];
  vector vertex_c = cloud->vertices[surface->indices_vertex[2]];

  normal normal_a = cloud->normals[surface->indices_vertex[0]];
  normal normal_b = cloud->normals[surface->indices_vertex[1]];
  normal normal_c = cloud->normals[surface->indices_vertex[2]];

  vector line_a = sub_vector(vertex_a, point);
  vector line_b = sub_vector(vertex_b, point);
  vector line_c = sub_vector(vertex_c, point);

  double c0 = norma(cross(line_b, line_c));
  double c1 = norma(cross(line_c, line_a));
  double c2 = norma(cross(line_a, line_b));

  geometry_surface result;
  result.geometric_normal = to_normal(cross(sub_vector(vertex_b, vertex_a), sub_vector(vertex_c, vertex_a)));
  result.surface_normal =
      to_normal(add_vector(add_vector(multiply(normal_a, c0), multiply(normal_b, c1)), multiply(normal_c, c2)));
  if (isnan(result.surface_normal.x)) {
    result.surface_normal = result.geometric_normal;
  }
  return result;
}

void transform_face_with_mutation(matrix transformation, face *surface) {
  polygon *cloud = surface->cloud;
  if (!cloud->is_transformed) {
    for (size_t i = 0; i < cloud->num_vertices; i++) {
      cloud->vertices[i] = transform(transformation, cloud->vertices[i]);
      cloud->normals[i] = transform(transformation, cloud->normals[i]);
    }
    cloud->is_transformed = true;
  }
}

box get_face_bounding_box(face *restrict  surface) {
  polygon *cloud = surface->cloud;
  vector vertex_a = cloud->vertices[surface->indices_vertex[0]];
  vector vertex_b = cloud->vertices[surface->indices_vertex[1]];
  vector vertex_c = cloud->vertices[surface->indices_vertex[2]];
  box aabb = {
      .max_x = fmax(fmax(vertex_a.x, vertex_b.x), vertex_c.x),
      .max_y = fmax(fmax(vertex_a.y, vertex_b.y), vertex_c.y),
      .max_z = fmax(fmax(vertex_a.z, vertex_b.z), vertex_c.z),
      .min_x = fmin(fmin(vertex_a.x, vertex_b.x), vertex_c.x),
      .min_y = fmin(fmin(vertex_a.y, vertex_b.y), vertex_c.y),
      .min_z = fmin(fmin(vertex_a.z, vertex_b.z), vertex_c.z)
  };

  aabb.center = new_vector(
      aabb.min_x + (aabb.max_x - aabb.min_x) / 2.0,
      aabb.min_y + (aabb.max_y - aabb.min_y) / 2.0,
      aabb.min_z + (aabb.max_z - aabb.min_z) / 2.0
  );

  return aabb;
}

double get_face_area(face *restrict  surface) {
  polygon *cloud = surface->cloud;
  vector vertex_a = cloud->vertices[surface->indices_vertex[0]];
  vector vertex_b = cloud->vertices[surface->indices_vertex[1]];
  vector vertex_c = cloud->vertices[surface->indices_vertex[2]];

  vector edge_ba = sub_vector(vertex_b, vertex_a);
  vector edge_ca = sub_vector(vertex_c, vertex_a);

  vector total = cross(edge_ba, edge_ca);
  double areaTotal = norma(total) / 2.0;
  return areaTotal;
}

geometry_surface get_face_surface_face_normal(face *restrict surface, vector point) {
  (void) point;
  polygon *cloud = surface->cloud;
  vector vertex_a = cloud->vertices[surface->indices_vertex[0]];
  vector vertex_b = cloud->vertices[surface->indices_vertex[1]];
  vector vertex_c = cloud->vertices[surface->indices_vertex[2]];

  geometry_surface result;
  result.geometric_normal = to_normal(cross(sub_vector(vertex_b, vertex_a), sub_vector(vertex_c, vertex_a)));
  result.surface_normal = cloud->normals[surface->index_normal];
  if (isnan(result.surface_normal.x)) {
    result.surface_normal = result.geometric_normal;
  }
  return result;
}

void transform_face_with_mutation_face_normal(matrix transformation, face *surface) {
  polygon *cloud = surface->cloud;
  if (!cloud->is_transformed) {
    for (size_t i = 0; i < cloud->num_vertices; i++) {
      cloud->vertices[i] = transform(transformation, cloud->vertices[i]);
    }
    size_t num_faces = cloud->num_vertices / 3;
    for (size_t i = 0; i < num_faces; i++) {
      cloud->normals[i] = transform(transformation, cloud->normals[i]);
    }
    cloud->is_transformed = true;
  }
}
