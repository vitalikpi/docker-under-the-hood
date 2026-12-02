curl "https://auth.docker.io/token?service=registry.docker.io&scope=repository:library/busybox:pull" -o token.json

export TOKEN=$(cat token.json | jq -r ".token")

curl -H "Authorization: Bearer $TOKEN" -H "Accept: application/vnd.docker.distribution.manifest.v2+json" "https://registry.hub.docker.com/v2/library/busybox/manifests/latest" -o manifests.json

export DIGEST=$(cat manifests.json| jq -r '.manifests[] | select(.platform.architecture == "arm64") | .digest')

curl -L -H "Authorization: Bearer $TOKEN"  "https://registry.hub.docker.com/v2/library/busybox/blobs/$DIGEST" -o manifest.json

export BLOB_DIGEST=$(cat manifest.json | jq -r '.layers[] | .digest')

curl -L -H "Authorization: Bearer $TOKEN"  "https://registry.hub.docker.com/v2/library/busybox/blobs/$BLOB_DIGEST" -o blob.tar

cat blob.tar | tar -xz -C "root"