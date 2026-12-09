FROM rockylinux/rockylinux:8-minimal

RUN microdnf --refresh makecache

RUN microdnf install -y \
    gcc-toolset-12 \
    git \
    make \
    openssl-devel \
    perl \
    python3.11-pip

RUN pip3 install --upgrade pip

RUN pip3 install cmake==3.29.6 conan==2.34.0 gcovr

# Hardcoding env variables to allow a container to use gcc 12,
# located in /opt/rh/gcc-toolset-12, without additional scripting
ENV PATH="/opt/rh/gcc-toolset-12/root/usr/bin:${PATH}"
ENV LD_LIBRARY_PATH="/opt/rh/gcc-toolset-12/root/usr/lib64:/opt/rh/gcc-toolset-12/root/usr/lib:${LD_LIBRARY_PATH}"