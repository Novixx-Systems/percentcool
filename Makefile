all:
	$(MAKE) -C native all

install:
	$(MAKE) -C native install

clean:
	$(MAKE) -C native clean

.PHONY: all install clean
