#include "logging.h"

void print_vector(vector vector) {
  fprintf(stderr, "%f , %f, %f, %f \n", vector.x, vector.y, vector.z, vector.w);
}

void print_matrix(matrix matriz) {
  fprintf(stderr, "<Matrix> \n");
  for (size_t i = 0; i < 4; i++) {
    for (size_t j = 0; j < 4; j++) {
      fprintf(stderr, "%f \t", matriz.elements[i][j]);
    }
    fprintf(stderr, "\n");
  }
  fprintf(stderr, "</Matrix> \n");
}

static void print_ident(size_t ident) {
  for (size_t i = 0; i < ident; i++) {
    fprintf(stderr, "   ");
  }
}

static void print_bvh_node(const bvh_tree *tree, uint32_t index, size_t ident) {
  const bvh_node *node = &tree->nodes[index];
  print_ident(ident);
  fprintf(stderr, "<Tree> \n");
  print_ident(ident);
  fprintf(stderr, "min corner: %f %f %f \n", node->min[0], node->min[1], node->min[2]);
  print_ident(ident);
  fprintf(stderr, "max corner: %f %f %f \n", node->max[0], node->max[1], node->max[2]);
  if (node->length > 0) {
    print_ident(ident);
    fprintf(stderr, "num: %u \n", node->length);
  } else {
    print_bvh_node(tree, node->first, ident + 1);
    print_bvh_node(tree, node->first + 1, ident + 1);
  }
  print_ident(ident);
  fprintf(stderr, "</Tree> \n");
}

void print_bvh(bvh_tree *tree, size_t ident) {
  if (tree == NULL || tree->num_of_nodes == 0) {
    return;
  }
  print_bvh_node(tree, 0, ident);
}
