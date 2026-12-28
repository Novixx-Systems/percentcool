CXX = c++
CXXFLAGS = -Wall -Wextra -pedantic -std=c++98 -I/usr/include/mysql
CPPFLAGS = -DPERCENTCOOL_FASTCGI -DPERCENTCOOL_MYSQL -DPERCENTCOOL_OPENSSL -DPERCENTCOOL_CURL -DPERCENTCOOL_CRYPT
LDLIBS = -lmysqlclient -lssl -lcrypto -lcurl -lcrypt

CORE = parser.cpp features.cpp platform.cpp

all: percentCool

percentCool: $(CORE) web.cpp server.cpp main.cpp parser.h platform.h web.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(CORE) web.cpp server.cpp main.cpp -o $@ $(LDLIBS)

selftest: $(CORE) parser.h platform.h selftest.cpp.test
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(CORE) selftest.cpp.test -o $@ $(LDLIBS)

test: selftest
	./selftest

integration: percentCool
	python3 integration_test.py

clean:
	rm -f selftest percentCool

.PHONY: all test integration clean
