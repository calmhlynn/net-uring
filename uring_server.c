#include <fcntl.h>
#include <liburing.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define PORT 8080
#define BUFFER_SIZE 1024
#define QUEUE_DEPTH 256

enum event_type { ACCEPT, READ, WRITE };

typedef struct request {
  enum event_type type;
  int client_socket;
  char buffer[BUFFER_SIZE];
  int read_bytes;
} request_t;

int setup_listening_socket(int port) {
  int sock;
  struct sockaddr_in srv_addr;

  sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock < 0) {
    perror("socket");
    exit(1);
  }

  int enable = 1;
  setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(int));

  memset(&srv_addr, 0, sizeof(srv_addr));

  srv_addr.sin_family = AF_INET;
  srv_addr.sin_port = htons(port);
  srv_addr.sin_addr.s_addr = INADDR_ANY;

  if (bind(sock, (const struct sockaddr *)&srv_addr, sizeof(srv_addr)) < 0) {
    perror("bind");
    exit(1);
  }

  if (listen(sock, 128) < 0) {
    perror("listen");
    exit(1);
  }
  return sock;
}

void add_accept_request(struct io_uring *ring, int server_socket) {
  struct io_uring_sqe *sqe = io_uring_get_sqe(ring);

  request_t *req = malloc(sizeof(request_t));
  req->type = ACCEPT;

  io_uring_prep_accept(sqe, server_socket, NULL, NULL, 0);
  io_uring_sqe_set_data(sqe, req);
}

void add_read_request(struct io_uring *ring, int client_socket) {
  struct io_uring_sqe *sqe = io_uring_get_sqe(ring);
  request_t *req = malloc(sizeof(request_t));
  req->type = READ;
  req->client_socket = client_socket;

  io_uring_prep_read(sqe, client_socket, req->buffer, BUFFER_SIZE, 0);
  io_uring_sqe_set_data(sqe, req);
}

void add_write_request(struct io_uring *ring, request_t *req) {
  struct io_uring_sqe *sqe = io_uring_get_sqe(ring);
  req->type = WRITE;

  io_uring_prep_write(sqe, req->client_socket, req->buffer, req->read_bytes, 0);
  io_uring_sqe_set_data(sqe, req);
}

int main() {
  int server_socket = setup_listening_socket(PORT);

  struct io_uring ring;
  io_uring_queue_init(QUEUE_DEPTH, &ring, 0);

  add_accept_request(&ring, server_socket);
  io_uring_submit(&ring);

  while (1) {
    struct io_uring_cqe *cqe;

    io_uring_wait_cqe(&ring, &cqe);

    request_t *req = (request_t *)cqe->user_data;

    if (cqe->res < 0) {
      fprintf(stderr, "Request failed: %s\n", strerror(-cqe->res));
      close(req->client_socket);
      free(req);
      io_uring_cqe_seen(&ring, cqe);
      continue;
    }

    switch (req->type) {
    case ACCEPT: {
      int client_socket = cqe->res;
      printf("Accepted new connection fd: %d\n", client_socket);

      add_read_request(&ring, client_socket);
      add_accept_request(&ring, server_socket);

      free(req);
      break;
    }
    case READ: {
      if (cqe->res == 0) {
        printf("Client fd %d disconnected.\n", req->client_socket);
        close(req->client_socket);
        free(req);
      } else {
        req->read_bytes = cqe->res;
        add_write_request(&ring, req);
      }
      break;
    }
    case WRITE: {
      add_read_request(&ring, req->client_socket);
      free(req);
      break;
    }
    }

    io_uring_submit(&ring);
    io_uring_cqe_seen(&ring, cqe);
  }

  return 0;
}
