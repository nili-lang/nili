#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.7.2
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=8fe1ee21827394a045885e0dc440e5c94c5041080b76ae86e296f368da3360f9 ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=fef02330f741da99cf3ef33dff5641a4b03fefab53e9b969afe9b116055f9a2e ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=dd29d296e852d098fa3076fb8ca6cc3bdb8f77bb461fb956322aa0f8734ebff8 ;;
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
