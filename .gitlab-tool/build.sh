mkdir -p build
cd build && cmake -DCMAKE_DENPEND_DIR=/data1/gitlab-runner/workspace -DCMAKE_EXPORT_COMPILE_COMMANDS=1 -DCMAKE_BUILD_TYPE=Release .. && make -j 8
