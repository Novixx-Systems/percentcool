# Note
This does not require any other webserver, since percentCool is technically a webserver

# FastCGI
Set `fastcgi=true` in `cool.cfg` to use the Unix socket
`/run/percentcool/percentcool.sock` instead of the built-in HTTP server.
Make sure `/run/percentcool` exists and is writable by apache and/or the user running percentCool.

# percentcool
percentCool is a programming language for creating websites.

# Requirements for compiling
You need the MySql.Data NuGet package (26.10.0) and BCrypt.Net-Next NuGet package (4.0.3)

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
