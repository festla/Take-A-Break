import asyncio
import websockets

SERVER_IP = "192.168.17.128"  # 你的Ubuntu IP
CLIENT_ID = "user1"

async def main():
    uri = f"ws://{SERVER_IP}:9000/ws/{CLIENT_ID}"

    async with websockets.connect(uri) as ws:
        print("已连接服务器")

        # 获取在线用户
        await ws.send("list")
        print("在线用户:", await ws.recv())

        # 发送广播
        await ws.send("broadcast:Hello everyone!")

        while True:
            msg = await ws.recv()
            print("收到:", msg)

asyncio.run(main())