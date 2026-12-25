#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.7.4
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=d9bf6662a0a61d2d991fbf5738eb1b98b6f00fe6cc1ca0b3a87082ebd7709f40 ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=ebd70b314cfe94ba67acaab528d55654cbe08da20c747f55b6b35c159405f903 ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=bf08129ac9bbe9890b34af3d178cbb3a3909c632c073c6a888fdfb8c53a095d3 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=d8111bcbcada07105ac6bcef9ec22cb50076ef017700ace5df38e084762873b3 ;;
    *)
        echo "there is no nili $version release for this system to start from. build one from the v0.3.0 tag, which" >&2
        echo "still has a compiler in c, build each tag after it with the one before up to v$version, and pass it:" >&2
        echo "make NILI=/path/to/nili" >&2
        exit 1 ;;
esac

dir=build/boot
mkdir -p $dir
curl -fsSL --retry 3 -o "$dir/$file" "https://github.com/nili-lang/nili/releases/download/v$version/$file" || {
    echo "cannot download $file. with a nili at hand: make NILI=/path/to/nili" >&2
    exit 1
}
if command -v sha256sum > /dev/null; then
    got=$(sha256sum < "$dir/$file")
else
    got=$(shasum -a 256 < "$dir/$file")
fi
if [ "${got%% *}" != "$sum" ]; then
    echo "$file is not the file that was released, its sha256 is ${got%% *}" >&2
    rm "$dir/$file"
    exit 1
fi
case $file in
    *.zip) unzip -qo "$dir/$file" -d $dir ;;
    *) tar xzf "$dir/$file" -C $dir ;;
esac
mv -f "$dir/$base"/nili* $dir/
