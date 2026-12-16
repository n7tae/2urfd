// Copyright © 2021 Thomas A. Early N7TAE
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#include <iostream>
#include <unistd.h>
#include <string.h>
#include <cstring>
#include <thread>
#include <chrono>
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/types.h>

#include "UnixDgramSocket.h"

CUnixDgramReader::CUnixDgramReader() : m_fd(-1) {}

CUnixDgramReader::~CUnixDgramReader()
{
	Close();
}

bool CUnixDgramReader::Open(const std::string &path)	// returns true on failure
{
	m_fd = socket(AF_UNIX, SOCK_DGRAM, 0);
	if (m_fd < 0)
	{
		std::cerr << "socket() failed for " << path << ": " << strerror(errno) << std::endl;
		return true;
	}
	//fcntl(fd, F_SETFL, O_NONBLOCK);

	memset(&m_addr, 0, sizeof(m_addr));
	m_addr.sun_family = AF_UNIX;
	strncpy(m_addr.sun_path+1, path.c_str(), path.size());

	int rval = bind(m_fd, (struct sockaddr *)&m_addr, offsetof(sockaddr_un, sun_path)+path.size()+1);
	if (rval < 0)
	{
		std::cerr << "bind() failed for " << path << ": " << strerror(errno) << std::endl;
		Close();
		return true;
	}
	m_path.assign(path);
	return false;
}

bool CUnixDgramReader::Receive(STCPacket *pack, unsigned timeout) const
{
	// socket valid ?
	if ( 0 > m_fd )
		return false;

	// control socket
	fd_set FdSet;
	FD_ZERO(&FdSet);
	FD_SET(m_fd, &FdSet);
	struct timeval tv;
	tv.tv_sec = timeout / 1000;
	tv.tv_usec = (timeout % 1000) * 1000;

	auto rval = select(m_fd + 1, &FdSet, 0, 0, &tv);
	if (rval <= 0) {
		if (rval < 0) {
			std::cerr << m_path << " select() error on transcoder socket: " << strerror(errno) << std::endl;
		}
		return false;
	}

	return Read(pack);
}

bool CUnixDgramReader::Read(STCPacket *pack) const
{
	auto len = read(m_fd, pack, sizeof(STCPacket));
	if (len != sizeof(STCPacket)) {
		std::cerr << m_path << " received transcoder packet is wrong size: " << len << " but should be " << sizeof(STCPacket) << std::endl;
		return false;
	}

	return true;
}

void CUnixDgramReader::Close()
{
	if (m_fd >= 0)
	{
		std::cout << "Closing unix socket '" << m_path << "'" << std::endl;
		close(m_fd);
	}
	m_fd = -1;
}

CUnixDgramWriter::CUnixDgramWriter() {}

CUnixDgramWriter::~CUnixDgramWriter() {}

void CUnixDgramWriter::SetUp(const std::string &path)	// returns true on failure
{
	// setup the socket address
	memset(&addr, 0, sizeof(addr));
	addr.sun_family = AF_UNIX;
	strncpy(addr.sun_path+1, path.c_str(), path.size());
	m_path.assign(path);
}

bool CUnixDgramWriter::Send(const STCPacket *pack) const
{
	auto len = Write(pack, sizeof(STCPacket));

	if (len != sizeof(STCPacket))
		return true;

	return false;
}

ssize_t CUnixDgramWriter::Write(const void *buf, ssize_t size) const
{
	// open the socket
	int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
	if (fd < 0)
	{
		std::cerr << "socket() failed for " << addr.sun_path+1 << ": " << strerror(errno) << std::endl;
		return -1;
	}
	// connect to the receiver
	int rval = connect(fd, (struct sockaddr *)&addr, offsetof(sockaddr_un, sun_path)+m_path.size()+1);
	if (rval < 0)
	{
		std::cerr << "connect() failed for " << m_path << ": " << strerror(errno) << std::endl;
		close(fd);
		return -1;
	}

	auto written = write(fd, buf, size);
	if (written != size) {
		std::cerr << "write on " << addr.sun_path+1;
		if (written < 0)
			std::cerr << m_path << " returned error: " << strerror(errno) << std::endl;
		else if (written == 0)
			std::cerr << m_path << " returned zero" << std::endl;
		else
			std::cerr << m_path << " only wrote " << written << " bytes, should be " << size << std::endl;
	}

	close(fd);
	return written;
}
