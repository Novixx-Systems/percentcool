all:
	$(MAKE) -C native all

test:
	$(MAKE) -C native test integration

clean:
	$(MAKE) -C native clean

.PHONY: all test clean
