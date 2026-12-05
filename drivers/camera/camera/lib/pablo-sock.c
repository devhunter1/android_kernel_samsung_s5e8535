// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2021 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#define pr_fmt(fmt) "[@][" KBUILD_MODNAME "] pablo-sock:%s: " fmt, __func__

#include <linux/kernel.h>
#include <linux/version.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/kthread.h>
#include <linux/errno.h>
#include <linux/types.h>
#include <linux/netdevice.h>
#include <linux/ip.h>
#include <linux/in.h>
#include <linux/tcp.h>
#include <linux/delay.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 7, 0))
#include <linux/sockptr.h>
#endif
#include <net/tcp.h>
#include "is-common-config.h"
#include "pablo-debug.h"
#include "pablo-sock.h"

#define INADDR_ADB INADDR_LOOPBACK

/*
 * PABLO_SOCK_RECV_ANY   : return after a single recv(), size may be < requested
 * PABLO_SOCK_RECV_EXACT : keep receiving until requested size is fully satisfied
 */
enum pablo_sock_recv_option {
	PABLO_SOCK_RECV_ANY,
	PABLO_SOCK_RECV_EXACT,
};

/*
 * callback sequence
 * connecting: on_accept -> on_connect -> on_open
 * disconnecting: on_close
 */

#define PSC_CONNECTED 1
struct pablo_sock_con {
	struct list_head list;
	struct socket *sock;
	unsigned long flags;
	struct pablo_sock_server *server;
	void *priv;
	char *recv_buf;
	u32 recv_size;
	enum pablo_sock_recv_option recv_opt;

	/* IS socket connection ops */
	int (*on_open)(struct pablo_sock_con *con);
	void (*on_close)(struct pablo_sock_con *con);
	int (*on_recv)(char *buf, size_t size);
};

#define PABLO_SOCK_SERVER_NAME_LEN 32
struct pablo_sock_server {
	char name[PABLO_SOCK_SERVER_NAME_LEN];
	int type;
	unsigned int ip;
	int port;
	bool blocking_accept;
	void *priv;

	struct socket *sock;
	struct task_struct *thread;
	atomic_t num_of_cons;
	u32 max_of_cons;
	struct list_head cons;
	spinlock_t slock;

	pablo_sock_msg_handler handler;
	atomic_t send_sid;

	/* IS socket server ops */
	int (*on_accept)(struct socket *newsock);
	int (*on_connect)(struct pablo_sock_con *con);
};

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 7, 0))
static inline int pablo_setsockopt(struct socket *sock, int optname, char *optval,
				   unsigned int optlen)
{
	return sock_setsockopt(sock, SOL_SOCKET, optname, KERNEL_SOCKPTR((void *)optval), optlen);
}

static inline int pablo_sock_set_reuseaddr(struct socket *s)
{
	sock_set_reuseaddr(s->sk);

	return 0;
}

static inline int pablo_tcp_sock_set_nodelay(struct socket *s)
{
	tcp_sock_set_nodelay(s->sk);

	return 0;
}

static inline int pablo_tcp_sock_set_cork(struct socket *s)
{
	tcp_sock_set_cork(s->sk, false);

	return 0;
}
#else
static inline int pablo_setsockopt(struct socket *sock, int optname, char *optval,
				   unsigned int optlen)
{
	mm_segment_t oldfs = get_fs();
	char __user *uoptval;
	int err;

	uoptval = (char __user __force *)optval;

	set_fs(KERNEL_DS);
	err = sock_setsockopt(sock, SOL_SOCKET, optname, uoptval, optlen);
	set_fs(oldfs);

	return err;
}

static inline int pablo_sock_set_reuseaddr(struct socket *s)
{
	int opt = 1;

	return pablo_setsockopt(s, SO_REUSEADDR, (char *)&opt, sizeof(opt));
}

static inline int pablo_tcp_sock_set_nodelay(struct socket *s)
{
	mm_segment_t oldfs = get_fs();
	int optval = 1;
	char __user *uoptval = (char *)&optval;
	int err;

	set_fs(KERNEL_DS);
	err = tcp_setsockopt(s->sk, SOL_TCP, TCP_NODELAY, uoptval, sizeof(uoptval));
	set_fs(oldfs);

	return err;
}

static inline int pablo_tcp_sock_set_cork(struct socket *s)
{
	mm_segment_t oldfs = get_fs();
	int optval = 0;
	char __user *uoptval = (char *)&optval;
	int err;

	set_fs(KERNEL_DS);
	err = tcp_setsockopt(s->sk, SOL_TCP, TCP_CORK, uoptval, sizeof(uoptval));
	set_fs(oldfs);

	return err;
}
#endif

/* IS socket functions */
static int pablo_sock_create(struct socket **sockp, int type, unsigned int ip, int port)
{
	struct sockaddr_in addr;
	struct socket *sock;
	int ret;

	ret = sock_create_kern(&init_net, PF_INET, type, 0, &sock);
	*sockp = sock;
	if (ret) {
		pr_err("failed to create socket: %d\n", ret);
		return ret;
	}

	/* TODO: SO_KEEPALIVE, SO_LINGER */
	ret = pablo_sock_set_reuseaddr(sock);
	if (ret) {
		pr_err("failed to set SO_REUSEADDR for socket: %d\n", ret);
		goto err_so_reuseaddr;
	}

	if (type == SOCK_STREAM) {
		ret = pablo_tcp_sock_set_nodelay(sock);
		if (ret) {
			pr_err("failed to set TCP_NODELAY for socket: %d\n", ret);
			goto err_tcp_nodelay;
		}

		ret = pablo_tcp_sock_set_cork(sock);
		if (ret) {
			pr_err("failed to unset TCP_CORK for socket: %d\n", ret);
			goto err_tcp_cork;
		}
	}

	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	addr.sin_addr.s_addr = (ip) ? htonl(ip) : htonl(INADDR_ANY);

	ret = kernel_bind(sock, (struct sockaddr *)&addr, sizeof(addr));

	if (ret == -EADDRINUSE) {
		pr_err("port %d already in use\n", port);
		goto err_addr_used;
	}

	if (ret) {
		pr_err("error trying to bind to port %d: %d\n", port, ret);
		goto err_bind;
	}

	return 0;

err_bind:
err_addr_used:
err_so_reuseaddr:
err_tcp_nodelay:
err_tcp_cork:
	sock_release(sock);

	return ret;
}

#if (LINUX_VERSION_CODE >= KERNEL_VERSION(5, 7, 0))
static inline int pablo_sock_set_rcvbuf(struct socket *s, int v)
{
	sock_set_rcvbuf(s->sk, v);

	return 0;
}
#else
static inline int pablo_sock_set_rcvbuf(struct socket *s, int v)
{
	int opt = v;

	return pablo_setsockopt(s, SO_RCVBUF, (char *)&opt, sizeof(opt));
}
#endif

static int pablo_sock_setbuf_size(struct socket *sock, int txsize, int rxsize)
{
	int opt;
	int ret;

	if (txsize) {
		opt = txsize;
		ret = pablo_setsockopt(sock, SO_SNDBUF, (char *)&opt, sizeof(opt));
		if (ret) {
			pr_err("failed to set send buffer size: %d\n", ret);
			return ret;
		}
	}

	if (rxsize) {
		ret = pablo_sock_set_rcvbuf(sock, rxsize);
		if (ret) {
			pr_err("failed to set receive buffer size: %d\n", ret);
			return ret;
		}
	}

	return 0;
}

static int pablo_sock_create_listen(struct socket **sockp, int type, unsigned int ip, int port)
{
	int ret;

	ret = pablo_sock_create(sockp, type, ip, port);
	if (ret) {
		pr_err("can't create socket\n");
		return ret;
	}

	ret = kernel_listen(*sockp, 5);
	if (ret) {
		pr_err("failed to listen socket: %d\n", ret);
		sock_release(*sockp);
	}

	return 0;
}

static int pablo_sock_send_stream(struct socket *sock, void *buf, int len, int timeout)
{
	int ret;
	long ticks = timeout * HZ;
	unsigned long then;
	struct __kernel_sock_timeval tv;

	while (1) {
		struct kvec iov = {
			.iov_base = buf,
			.iov_len = len,
		};

		struct msghdr msg = {
			.msg_flags = (timeout == 0) ? MSG_DONTWAIT : 0,
		};

		if (timeout) {
			tv.tv_sec = timeout / 1000;
			tv.tv_usec = (timeout % 1000) * 1000;

			ret = pablo_setsockopt(sock, SO_SNDTIMEO_NEW, (char *)&tv, sizeof(tv));
			if (ret) {
				pr_err("failed to set SO_SNDTIMEO(%ld.%06d) for socket: %d\n",
				       (long)tv.tv_sec, (int)tv.tv_usec, ret);
				return ret;
			}
		}

		then = jiffies;
		ret = kernel_sendmsg(sock, &msg, &iov, 1, len);
		if (timeout)
			ticks -= jiffies - then;

		if (ret == len)
			return 0;

		if (ret < 0) {
			if (ret == -EAGAIN)
				continue;
			else
				return ret;
		}

		if (ret == 0) {
			pr_err("Software caused connection abort\n");
			return -ECONNABORTED;
		}

		if (timeout && (ticks <= 0))
			return -EAGAIN;

		buf = ((char *)buf) + ret;
		len -= ret;
	}

	return 0;
}

static int pablo_sock_recv_stream(struct socket *sock, void *buf, int len, int timeout,
				  enum pablo_sock_recv_option recv_opt)
{
	int ret;
	long ticks = timeout * HZ;
	unsigned long then;
	struct __kernel_sock_timeval tv;

	while (1) {
		struct kvec iov = {
			.iov_base = buf,
			.iov_len = len,
		};

		struct msghdr msg = {
			.msg_flags = 0,
		};

		if (timeout) {
			tv.tv_sec = timeout / 1000;
			tv.tv_usec = (timeout % 1000) * 1000;

			ret = pablo_setsockopt(sock, SO_RCVTIMEO_NEW, (char *)&tv, sizeof(tv));
			if (ret) {
				pr_err("failed to set SO_RCVTIMEO(%ld.%06d) for socket: %d\n",
				       (long)tv.tv_sec, (int)tv.tv_usec, ret);
				return ret;
			}
		}

		then = jiffies;
		ret = kernel_recvmsg(sock, &msg, &iov, 1, len, 0);
		if (timeout)
			ticks -= jiffies - then;

		if (ret < 0) {
			if (ret == -EAGAIN)
				continue;
			else
				return ret;
		}

		if (ret == 0) {
			pr_err("Connection reset by peer\n");
			return -ECONNRESET;
		}

		if (recv_opt == PABLO_SOCK_RECV_ANY)
			return ret;

		buf = ((char *)buf) + ret;
		len -= ret;

		if (len == 0)
			return 0;

		if (timeout && (ticks <= 0))
			return -ETIMEDOUT;
	}
}

/* IS socket connection functions */
static int pablo_sock_con_open(struct pablo_sock_con **newconp, struct socket *newsock,
			       struct pablo_sock_server *svr)
{
	struct pablo_sock_con *newcon;
	int ret;

	newcon = pablo_zalloc(sizeof(*newcon), GFP_KERNEL);
	if (!newcon) {
		pr_err("failed to alloc new connection for %s\n", svr->name);
		return -ENOMEM;
	}

	newcon->sock = newsock;
	newcon->server = svr;

	if (svr->on_connect) {
		ret = svr->on_connect(newcon);
		if (ret) {
			pr_err("connect callback error: %d\n", ret);
			pablo_free(newcon);
			return ret;
		}
	}

	spin_lock(&svr->slock);
	atomic_inc(&svr->num_of_cons);
	list_add_tail(&newcon->list, &svr->cons);
	spin_unlock(&svr->slock);

	set_bit(PSC_CONNECTED, &newcon->flags);

	if (newcon->on_open) {
		ret = newcon->on_open(newcon);
		if (ret) {
			pr_err("open callback error: %d\n", ret);
			clear_bit(PSC_CONNECTED, &newcon->flags);
			spin_lock(&svr->slock);
			atomic_dec(&svr->num_of_cons);
			list_del(&newcon->list);
			spin_unlock(&svr->slock);
			pablo_free(newcon);
			return ret;
		}
	}

	*newconp = newcon;

	return 0;
}

static void pablo_sock_con_close(struct pablo_sock_con *con)
{
	if (con && test_and_clear_bit(PSC_CONNECTED, &con->flags)) {
		if (con->on_close)
			con->on_close(con);

		kernel_sock_shutdown(con->sock, SHUT_RDWR);
		sock_release(con->sock);

		spin_lock(&con->server->slock);
		atomic_dec(&con->server->num_of_cons);
		list_del(&con->list);
		spin_unlock(&con->server->slock);

		pablo_free(con);
	}
}

static int pablo_sock_con_send_stream(struct pablo_sock_con *con, void *buf, int len, int timeout)
{
	int ret;

	if (!test_bit(PSC_CONNECTED, &con->flags))
		return -ENOTCONN;

	if (!buf)
		return -EINVAL;

	ret = pablo_sock_send_stream(con->sock, buf, len, timeout);
	if (ret) {
		pr_err("send stream error: %d\n", ret);

		if (ret != -EWOULDBLOCK && ret != -EAGAIN)
			pablo_sock_con_close(con);
	}

	return ret;
}

static int pablo_sock_con_recv_stream(struct pablo_sock_con *con, void *buf, int len, int timeout)
{
	int ret;

	if (!test_bit(PSC_CONNECTED, &con->flags))
		return -ENOTCONN;

	ret = pablo_sock_recv_stream(con->sock, buf, len, timeout, con->recv_opt);
	if (ret < 0) {
		pr_err("recv stream error: %d\n", ret);

		if (ret == -EWOULDBLOCK || ret == -ETIMEDOUT)
			return ret;

		pablo_sock_con_close(con);
		return ret;
	}

	return ret;
}

#define PABLO_SOCK_TIMEOUT 1000
static int pablo_sock_con_recv_thread(void *data)
{
	struct pablo_sock_con *con = (struct pablo_sock_con *)data;
	int ret;

	while (!kthread_should_stop()) {
		ret = pablo_sock_con_recv_stream(con, con->recv_buf, con->recv_size,
						 PABLO_SOCK_TIMEOUT);

		if (ret < 0) {
			if (ret == -EWOULDBLOCK || ret == -ETIMEDOUT)
				continue;
			break;
		}

		if (con->on_recv)
			con->on_recv(con->recv_buf, con->recv_size);
	}

	pr_info("terminate %s (ret: %d)", __func__, ret);

	return 0;
}

/* IS socket server functions */
static int pablo_sock_server_accept(struct pablo_sock_server *svr)
{
	struct socket *sock = svr->sock;
	struct socket *newsock;
	struct pablo_sock_con *newcon;
	int ret;

	ret = kernel_accept(sock, &newsock, svr->blocking_accept ? 0 : O_NONBLOCK);
	if (ret < 0)
		return ret;

	if (svr->on_accept) {
		ret = svr->on_accept(newsock);
		if (ret) {
			pr_err("accept callback error: %d\n", ret);
			sock_release(newsock);
			return ret;
		}
	}

	ret = pablo_sock_con_open(&newcon, newsock, svr);
	if (ret) {
		pr_err("failed to open new connection for %s\n", svr->name);
		sock_release(newsock);
		return ret;
	}

	return ret;
}

static int pablo_sock_server_thread(void *data)
{
	struct pablo_sock_server *svr = (struct pablo_sock_server *)data;
	int ret;
	long timeo = msecs_to_jiffies(200);

	ret = pablo_sock_create_listen(&svr->sock, svr->type, svr->ip, svr->port);
	if (ret)
		return ret;

	while (!kthread_should_stop()) {
		ret = pablo_sock_server_accept(svr);
		if (ret == -EAGAIN) {
			set_current_state(TASK_INTERRUPTIBLE);
			schedule_timeout(timeo);
			set_current_state(TASK_RUNNING);
		} else if (ret) {
			pr_err("server accept error: %d\n", ret);
		}
	}

	kernel_sock_shutdown(svr->sock, SHUT_RDWR);
	sock_release(svr->sock);

	return 0;
}

static int pablo_sock_server_start(struct pablo_sock_server *svr)
{
	int ret = 0;

	svr->thread = kthread_run(pablo_sock_server_thread, (void *)svr, "sock-%s", svr->name);
	if (IS_ERR(svr->thread)) {
		pr_err("failed to start socket server thread for %s\n", svr->name);
		ret = PTR_ERR(svr->thread);
		svr->thread = NULL;
		goto err_run_server_thread;
	}

	atomic_set(&svr->num_of_cons, 0);
	INIT_LIST_HEAD(&svr->cons);
	spin_lock_init(&svr->slock);

err_run_server_thread:
	return ret;
}

static int pablo_sock_server_stop(struct pablo_sock_server *svr)
{
	struct pablo_sock_con *con, *temp;
	int ret;

	if (!svr)
		return -EINVAL;

	if (svr->thread)
		ret = kthread_stop(svr->thread);
	svr->thread = NULL;

	list_for_each_entry_safe(con, temp, &svr->cons, list)
		pablo_sock_con_close(con);

	return 0;
}

#if IS_ENABLED(CONFIG_PABLO_TUNING_SOCKET)
/* for tuning interface */
#define TUNING_PORT	5672
#define TUNING_BUF_SIZE SZ_512K

#define TUNING_CONTROL	0
#define TUNING_JSON	1
#define TUNING_IMAGE	2
#define TUNING_MAX	3

struct pablo_sock_server *tuning_svr;
struct mutex ts_mlock;

struct pablo_tuning_con {
	char read_buf[TUNING_BUF_SIZE];
	char write_buf[TUNING_BUF_SIZE];
	struct file *filp;
};

struct pablo_tuning_svr {
	atomic_t num_of_filp;
	struct file *filp[TUNING_MAX];
};

int pablo_tuning_on_open(struct pablo_sock_con *con)
{
	struct pablo_tuning_con *ptc;
	struct pablo_tuning_svr *its = (struct pablo_tuning_svr *)tuning_svr->priv;
	unsigned int cur_con_idx;
	int ret;

	ptc = pablo_zalloc(sizeof(*ptc), GFP_KERNEL);
	if (!ptc) {
		pr_err("failed to alloc connection private data\n");
		return -ENOMEM;
	}
	con->priv = (void *)ptc;
	con->recv_opt = PABLO_SOCK_RECV_EXACT;

	ret = pablo_sock_setbuf_size(con->sock, TUNING_BUF_SIZE, TUNING_BUF_SIZE);
	if (ret) {
		pr_err("failed to set buf size for %p to %d\n", con, TUNING_BUF_SIZE);
		goto err_set_buf_size;
	}

	/* a number of connection includes new connecting socket */
	cur_con_idx = atomic_read(&con->server->num_of_cons) - 1;

	if (cur_con_idx >= TUNING_MAX) {
		pr_err("a number of con. is exceed: %d\n", TUNING_MAX);
		ret = -EMFILE;
		goto err_too_many_con;
	}

	if (its->filp[cur_con_idx]) {
		ptc->filp = its->filp[cur_con_idx];
		ptc->filp->private_data = con;
	} else {
		pr_err("there is no valid opened file for %d\n", cur_con_idx);
		ret = -ENOENT;
		goto err_invalid_filp;
	}

	return 0;

err_invalid_filp:
err_too_many_con:
err_set_buf_size:
	pablo_free(ptc);

	return ret;
}

void pablo_tuning_on_close(struct pablo_sock_con *con)
{
	struct pablo_tuning_con *ptc;

	if (con) {
		ptc = (struct pablo_tuning_con *)con->priv;
		ptc->filp->private_data = NULL;
		pablo_free(ptc);
	}
}

int pablo_tuning_on_accept(struct socket *newsock)
{
	return 0;
}

int pablo_tuning_on_connect(struct pablo_sock_con *newcon)
{
	newcon->on_open = pablo_tuning_on_open;
	newcon->on_close = pablo_tuning_on_close;

	return 0;
}

int pablo_tuning_start(void)
{
	struct pablo_tuning_svr *its;
	int ret;

	tuning_svr = pablo_zalloc(sizeof(*tuning_svr), GFP_KERNEL);
	if (!tuning_svr) {
		pr_err("failed to alloc tuning server\n");
		return -ENOMEM;
	}

	strncpy(tuning_svr->name, "tuning", sizeof(tuning_svr->name) - 1);
	tuning_svr->type = SOCK_STREAM;
	tuning_svr->ip = INADDR_ADB;
	tuning_svr->port = TUNING_PORT;
	tuning_svr->blocking_accept = false;

	tuning_svr->on_accept = pablo_tuning_on_accept;
	tuning_svr->on_connect = pablo_tuning_on_connect;

	its = pablo_zalloc(sizeof(*its), GFP_KERNEL);
	if (!its) {
		pr_err("failed to alloc tuning server private data\n");
		pablo_free(tuning_svr);
		return -ENOMEM;
	}
	tuning_svr->priv = (void *)(its);
	atomic_set(&its->num_of_filp, 0);

	ret = pablo_sock_server_start(tuning_svr);
	if (ret) {
		pr_err("failed to start socket server for %s\n", tuning_svr->name);
		pablo_free(its);
		pablo_free(tuning_svr);
		tuning_svr = NULL;
	}

	return ret;
}

void pablo_tuning_stop(void *data)
{
	if (tuning_svr) {
		pablo_sock_server_stop(tuning_svr);
		pablo_free(tuning_svr->priv);
		pablo_free(tuning_svr);
		tuning_svr = NULL;
	}
}

static ssize_t pablo_tuning_read(struct file *filp, char __user *buf, size_t len, loff_t *ppos)
{
	struct pablo_sock_con *con = (struct pablo_sock_con *)filp->private_data;
	struct pablo_sock_con *other_con, *temp;
	struct pablo_tuning_con *ptc;
	struct pablo_sock_server *server;
	int ret;

	if (!con)
		return -EINVAL;

	if (!test_bit(PSC_CONNECTED, &con->flags))
		return -ENOTCONN;

	ptc = (struct pablo_tuning_con *)con->priv;
	server = con->server;

	if (len > TUNING_BUF_SIZE)
		len = TUNING_BUF_SIZE;

	ret = pablo_sock_con_recv_stream(con, ptc->read_buf, len, 0);
	if (ret) {
		/*
		 * We can realize that the client was diconnected with this error.
		 * Any connected sockets which are waiting for client to receivce
		 * messages could get this error due to client's disconnection.
		 * So, we need to reset all connected sockets to restart.
		 */
		if (ret == -ECONNRESET) {
			list_for_each_entry_safe(other_con, temp, &server->cons, list)
				pablo_sock_con_close(other_con);
		}

		return ret;
	}

	ret = copy_to_user(buf, ptc->read_buf, len);
	if (ret) {
		pr_err("failed to copy to user: %d\n", ret);
		return -EPERM;
	}

	return len;
}

static ssize_t pablo_tuning_write(struct file *filp, const char __user *buf, size_t len,
				  loff_t *ppos)
{
	struct pablo_sock_con *con = (struct pablo_sock_con *)filp->private_data;
	struct pablo_tuning_con *ptc;
	int ret;

	if (!con)
		return -EINVAL;

	if (!test_bit(PSC_CONNECTED, &con->flags))
		return -ENOTCONN;

	ptc = (struct pablo_tuning_con *)con->priv;

	if (len > TUNING_BUF_SIZE)
		len = TUNING_BUF_SIZE;

	ret = copy_from_user(ptc->write_buf, buf, len);
	if (ret) {
		pr_err("failed to copy from user: %d\n", ret);
		return -EPERM;
	}

	ret = pablo_sock_con_send_stream(con, ptc->write_buf, len, 0);
	if (ret)
		return ret;

	return len;
}

static int pablo_tuning_open(struct inode *inode, struct file *filp)
{
	struct pablo_tuning_svr *its;
	unsigned int num_of_filp;
	int ret;

	mutex_lock(&ts_mlock);

	if (!tuning_svr) {
		ret = pablo_tuning_start();
		if (ret) {
			pr_err("failed to start tuning server: %d\n", ret);
			mutex_unlock(&ts_mlock);
			return ret;
		}
	}

	its = (struct pablo_tuning_svr *)tuning_svr->priv;
	num_of_filp = atomic_read(&its->num_of_filp);
	if (num_of_filp >= TUNING_MAX) {
		mutex_unlock(&ts_mlock);
		return -EINVAL;
	}

	its->filp[num_of_filp] = filp;
	atomic_inc(&its->num_of_filp);

	filp->private_data = NULL;

	mutex_unlock(&ts_mlock);

	return 0;
}

static int pablo_tuning_close(struct inode *inodep, struct file *filp)
{
	struct pablo_sock_con *con = (struct pablo_sock_con *)filp->private_data;
	struct pablo_tuning_svr *its = (struct pablo_tuning_svr *)tuning_svr->priv;

	mutex_lock(&ts_mlock);

	if (con)
		pablo_sock_con_close(con);

	if (!atomic_dec_return(&its->num_of_filp))
		pablo_tuning_stop(NULL);

	mutex_unlock(&ts_mlock);

	return 0;
}

static const struct file_operations pablo_tuning_fops = {
	.owner		= THIS_MODULE,
	.read		= pablo_tuning_read,
	.write		= pablo_tuning_write,
	.open		= pablo_tuning_open,
	.release	= pablo_tuning_close,
};

struct miscdevice pablo_tuning_device = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "pablo_tuning_socket",
	.fops	= &pablo_tuning_fops,
};
#endif

#if IS_ENABLED(CONFIG_PABLO_EIST_SERVER)

#define EIST_PORT 2157
#define EIST_RECV_BUF_SIZE SZ_1K
#define EIST_SEND_BUF_SIZE EIST_BUF_SIZE

struct pablo_eist_con {
	char recv_buf[EIST_RECV_BUF_SIZE];
	struct task_struct *recv_thread;
};

struct pablo_sock_server *eist_svr;

static int pablo_eist_on_open(struct pablo_sock_con *con)
{
	struct pablo_eist_con *pec;
	int ret;

	if (atomic_read(&eist_svr->num_of_cons) > eist_svr->max_of_cons) {
		pr_err("[EIST-SVR] max num of cons reached");
		return -EDQUOT;
	}

	pec = pablo_zalloc(sizeof(*pec), GFP_KERNEL);
	if (!pec)
		return -ENOMEM;

	con->priv = (void *)pec;
	ret = pablo_sock_setbuf_size(con->sock, EIST_SEND_BUF_SIZE, EIST_RECV_BUF_SIZE);
	if (ret) {
		pr_err("[EIST-SVR] failed to set buf size for %p to 0x%x, 0x%x\n", con,
		       EIST_SEND_BUF_SIZE, EIST_RECV_BUF_SIZE);
		goto err_eist_on_open;
	}

	con->recv_buf = pec->recv_buf;
	con->recv_size = EIST_RECV_BUF_SIZE;
	con->recv_opt = PABLO_SOCK_RECV_ANY;
	con->on_recv = eist_svr->handler;

	pec->recv_thread =
		kthread_run(pablo_sock_con_recv_thread, (void *)con, "pablo_eist_recv_thread");
	if (IS_ERR(pec->recv_thread)) {
		pr_err("[EIST-SVR] failed to start pablo_eist_recv_thread\n");
		ret = -ENOMEM;
		goto err_eist_on_open;
	}

	pr_info("[EIST-SVR] client connected\n");

	return 0;

err_eist_on_open:
	pablo_free(pec);

	return ret;
}

static void pablo_eist_on_close(struct pablo_sock_con *con)
{
	struct pablo_eist_con *pec;

	if (con) {
		pec = (struct pablo_eist_con *)con->priv;
		if (pec)
			pablo_free(pec);
	}

	pr_info("[EIST-SVR] client disconnected\n");
}

static int pablo_eist_on_connect(struct pablo_sock_con *newcon)
{
	newcon->on_open = pablo_eist_on_open;
	newcon->on_close = pablo_eist_on_close;

	return 0;
}

/* The EIST server is started by an external trigger (e.g., sysfs) */
int pablo_eist_server_start(pablo_sock_msg_handler handler, u32 max_of_cons)
{
	int ret;

	if (eist_svr) {
		pr_err("[EIST-SVR] server already started\n");
		return -EINVAL;
	}

	eist_svr = pablo_zalloc(sizeof(*eist_svr), GFP_KERNEL);
	if (!eist_svr) {
		pr_err("[EIST-SVR] failed to allocate memory for server\n");
		return -ENOMEM;
	}

	strscpy(eist_svr->name, "EIST", sizeof(eist_svr->name));
	eist_svr->type = SOCK_STREAM;
	eist_svr->ip = INADDR_ADB;
	eist_svr->port = EIST_PORT;
	eist_svr->blocking_accept = false;
	eist_svr->max_of_cons = max_of_cons;
	eist_svr->handler = handler;
	eist_svr->on_connect = pablo_eist_on_connect;
	atomic_set(&eist_svr->send_sid, 0);

	ret = pablo_sock_server_start(eist_svr);
	if (ret) {
		pr_err("[EIST-SVR] failed to start socket server for %s\n", eist_svr->name);
		pablo_free(eist_svr);
		eist_svr = NULL;
	}

	return ret;
}
EXPORT_SYMBOL_GPL(pablo_eist_server_start);

void pablo_eist_server_stop(void)
{
	if (eist_svr) {
		pablo_sock_server_stop(eist_svr);
		pablo_free(eist_svr);
		eist_svr = NULL;
	}
}
EXPORT_SYMBOL_GPL(pablo_eist_server_stop);

int pablo_eist_server_send(char *buf, size_t len)
{
	struct pablo_sock_con *con, *temp;

	if (!eist_svr) {
		pr_err("[EIST-SVR] server is null");
		return -ENODEV;
	}

	if (!atomic_read(&eist_svr->num_of_cons)) {
		pr_info("[EIST-SVR] no client connected");
		return -ENOTCONN;
	}

	atomic_inc(&eist_svr->send_sid);

	list_for_each_entry_safe(con, temp, &eist_svr->cons, list)
		pablo_sock_con_send_stream(con, buf, len, 0);

	return 0;
}
EXPORT_SYMBOL_GPL(pablo_eist_server_send);

bool pablo_eist_server_is_working(void)
{
	if (!eist_svr)
		return false;

	if (!eist_svr->thread)
		return false;

	if (!atomic_read(&eist_svr->num_of_cons))
		return false;

	return true;
}
EXPORT_SYMBOL_GPL(pablo_eist_server_is_working);

u32 pablo_eist_server_get_send_id(void)
{
	if (eist_svr)
		return atomic_read(&eist_svr->send_sid);

	return 0;
}
EXPORT_SYMBOL_GPL(pablo_eist_server_get_send_id);

#endif

int pablo_sock_init(void)
{
	int ret = 0;

#if IS_ENABLED(CONFIG_PABLO_TUNING_SOCKET)
	/* tuning misc device */
	ret = misc_register(&pablo_tuning_device);
	if (ret)
		pr_err("failed to register pablo_tuning_socket devices\n");

	mutex_init(&ts_mlock);
#endif

	return ret;
}
EXPORT_SYMBOL_GPL(pablo_sock_init);

void pablo_sock_exit(void)
{
#if IS_ENABLED(CONFIG_PABLO_TUNING_SOCKET)
	/* tuning misc device */
	misc_deregister(&pablo_tuning_device);
#endif

#if IS_ENABLED(CONFIG_PABLO_EIST_SERVER)
	pablo_eist_server_stop();
#endif
}
EXPORT_SYMBOL_GPL(pablo_sock_exit);

#ifndef MODULE
module_init(pablo_sock_init);
module_exit(pablo_sock_exit);
#endif

MODULE_AUTHOR("Jeongtae Park <jtp.park@samsung.com>");
MODULE_DESCRIPTION("Socket layer for Pablo");
MODULE_LICENSE("GPL");
