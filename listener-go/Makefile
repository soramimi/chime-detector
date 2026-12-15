

entry:


main: main.go notification.go go.mod
	go build -o main .

deploy: main
	install -m 755 main /home/soramimi/chime-detector/chime-detector


