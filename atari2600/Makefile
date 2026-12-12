all:
	./build.sh

test: all
	python3 test/runall.py build/test

clean:
	rm -rf build

.PHONY: all test clean
