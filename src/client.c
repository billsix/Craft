/*
 * Copyright (C) 2013 Michael Fogleman
 *               2020 William Emerison Six
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifdef _WIN32
#include <winsock2.h>

#include <windows.h>
#define close closesocket
#define sleep Sleep
#else
#include <netdb.h>
#include <unistd.h>
#endif

#include "client.h"
#include "tinycthread.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUEUE_SIZE 1048576
#define RECV_SIZE 4096

static int client_enabled = 0, running = 0, sd = 0, qsize = 0;
static char* queue = 0;
static thrd_t recv_thread;
static mtx_t mutex;

void client_enable(void) { client_enabled = 1; }

void client_disable(void) { client_enabled = 0; }

int get_client_enabled(void) { return client_enabled; }

int client_sendall(int socket_descriptor, const char* data, int length) {
  if (!client_enabled) {
    return 0;
  }
  int count = 0;
  while (count < length) {
    int n =
        (int)send(socket_descriptor, data + count, (size_t)(length - count), 0);
    if (n == -1) {
      return -1;
    }
    count += n;
  }
  return 0;
}

void client_send(const char* data) {
  if (!client_enabled) {
    return;
  }
  if (client_sendall(sd, data, (int)strlen(data)) == -1) {
    perror("client_sendall");
    exit(1);
  }
}

void client_version(int version) {
  if (!client_enabled) {
    return;
  }
  char buffer[1024];
  snprintf(buffer, 1024, "V,%d\n", version);
  client_send(buffer);
}

void client_login(const char* username, const char* identity_token) {
  if (!client_enabled) {
    return;
  }
  char buffer[1024];
  snprintf(buffer, 1024, "A,%s,%s\n", username, identity_token);
  client_send(buffer);
}

void client_position(float x, float y, float z, float rx, float ry) {
  if (!client_enabled) {
    return;
  }
  static float px, py, pz, prx, pry = 0;
  float distance = (px - x) * (px - x) + (py - y) * (py - y) +
                   (pz - z) * (pz - z) + (prx - rx) * (prx - rx) +
                   (pry - ry) * (pry - ry);
  if (distance < 0.0001) {
    return;
  }
  px = x;
  py = y;
  pz = z;
  prx = rx;
  pry = ry;
  char buffer[1024];
  snprintf(buffer, 1024, "P,%.2f,%.2f,%.2f,%.2f,%.2f\n", x, y, z, rx, ry);
  client_send(buffer);
}

void client_chunk(int p, int q, int key) {
  if (!client_enabled) {
    return;
  }
  char buffer[1024];
  snprintf(buffer, 1024, "C,%d,%d,%d\n", p, q, key);
  client_send(buffer);
}

void client_block(int x, int y, int z, int w) {
  if (!client_enabled) {
    return;
  }
  char buffer[1024];
  snprintf(buffer, 1024, "B,%d,%d,%d,%d\n", x, y, z, w);
  client_send(buffer);
}

void client_light(int x, int y, int z, int w) {
  if (!client_enabled) {
    return;
  }
  char buffer[1024];
  snprintf(buffer, 1024, "L,%d,%d,%d,%d\n", x, y, z, w);
  client_send(buffer);
}

void client_sign(int x, int y, int z, int face, const char* text) {
  if (!client_enabled) {
    return;
  }
  char buffer[1024];
  snprintf(buffer, 1024, "S,%d,%d,%d,%d,%s\n", x, y, z, face, text);
  client_send(buffer);
}

void client_talk(const char* text) {
  if (!client_enabled) {
    return;
  }
  if (strlen(text) == 0) {
    return;
  }
  char buffer[1024];
  snprintf(buffer, 1024, "T,%s\n", text);
  client_send(buffer);
}

char* client_recv(void) {
  if (!client_enabled) {
    return 0;
  }
  char* result = 0;
  mtx_lock(&mutex);
  const char* p = queue + qsize - 1;
  while (p >= queue && *p != '\n') {
    p--;
  }
  if (p >= queue) {
    int length = (int)(p - queue + 1);
    result = malloc_or_exit(sizeof(char) * (size_t)(length + 1));
    memcpy(result, queue, sizeof(char) * (size_t)length);
    result[length] = '\0';
    int remaining = qsize - length;
    memmove(queue, p + 1, (size_t)remaining);
    qsize -= length;
  }
  mtx_unlock(&mutex);
  return result;
}

int recv_worker(void* arg) {
  (void)arg;  // the thrd_start_t signature; no argument is passed
  char* const data = malloc_or_exit(sizeof(char) * RECV_SIZE);
  while (1) {
    int length;
    if ((length = (int)recv(sd, data, RECV_SIZE - 1, 0)) <= 0) {
      if (running) {
        perror("recv");
        exit(1);
      } else {
        break;
      }
    }
    data[length] = '\0';
    while (1) {
      int done = 0;
      mtx_lock(&mutex);
      if (qsize + length < QUEUE_SIZE) {
        memcpy(queue + qsize, data, sizeof(char) * (size_t)(length + 1));
        qsize += length;
        done = 1;
      }
      mtx_unlock(&mutex);
      if (done) {
        break;
      }
      sleep(0);
    }
  }
  free(data);
  return 0;
}

void client_connect(const char* hostname, int port) {
  if (!client_enabled) {
    return;
  }
  const struct hostent* host;
  struct sockaddr_in address;
  if ((host = gethostbyname(hostname)) == 0) {
    perror("gethostbyname");
    exit(1);
  }
  memset(&address, 0, sizeof(address));
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = ((struct in_addr*)(host->h_addr_list[0]))->s_addr;
  address.sin_port = htons((uint16_t)port);
  if ((sd = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
    perror("socket");
    exit(1);
  }
  if (connect(sd, (struct sockaddr*)&address, sizeof(address)) == -1) {
    perror("connect");
    exit(1);
  }
}

void client_start(void) {
  if (!client_enabled) {
    return;
  }
  running = 1;
  queue = (char*)calloc_or_exit(QUEUE_SIZE, sizeof(char));
  qsize = 0;
  mtx_init(&mutex, mtx_plain);
  if (thrd_create(&recv_thread, recv_worker, NULL) != thrd_success) {
    perror("thrd_create");
    exit(1);
  }
}

void client_stop(void) {
  if (!client_enabled) {
    return;
  }
  running = 0;
  close(sd);
  // if (thrd_join(recv_thread, NULL) != thrd_success) {
  //     perror("thrd_join");
  //     exit(1);
  // }
  // mtx_destroy(&mutex);
  qsize = 0;
  free(queue);
}
