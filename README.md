# Note
This does not require any other webserver, since percentCool is technically a webserver

# FastCGI
Set `fastcgi=true` in `cool.cfg` to use the Unix socket
`/run/percentcool/percentcool.sock` instead of the built-in HTTP server.
Make sure `/run/percentcool` exists and is writable by apache and/or the user running percentCool.

# percentcool
percentCool is a programming language for creating websites.

# Requirements for compiling
You need the development libraries for MySQL, OpenSSL, libcrypt, and libcurl to compile percentCool.

Or if you are compiling for Windows NT 3.51 (yes, we really support it!), you need OpenWatcom C/C++ compiler (2.0)

If compiling for modern Windows, you need a recent version of Visual Studio with C++ development tools installed (and CMake).

# Tutorial
This is a tutorial on how to program in percentCool, this tutorial is a work-in-progress.

1. Create a file called index.html or index.cool
2. start the webserver
3. paste the following Hello World code:
```
    <%cool
    echo "Hello World"
    %>
```

you can of course also use HTML. but when in "cool" mode you cannot use HTML.

To use HTML, exit "cool" mode first, to do that, type
```
    %>
```
and type your HTML on the lines below.
