import sqlite3
import time

import pandas as pd
import streamlit as st

st.set_page_config(
    page_title="IoT Fall Monitor",
    layout="wide"
)

st.title("Real-Time IoT Fall Detection")

st.caption(
    "Two ESP32 Sensor Nodes | ESP32 MQTT Broker"
)


@st.fragment(run_every="2s")
def dashboard():

    with sqlite3.connect("fall_monitor.db") as db:

        readings = pd.read_sql_query("""
        SELECT * FROM records
        WHERE kind = 'telemetry'
        ORDER BY id DESC LIMIT 1000
        """, db)

        events = pd.read_sql_query("""
        SELECT * FROM records
        WHERE kind = 'event'
        ORDER BY id DESC
        """, db)

    st.metric("Total Fall Alerts", len(events))

    columns = st.columns(2)

    for index, node in enumerate(["node01", "node02"]):

        with columns[index]:

            st.subheader(f"Client {index + 1}")

            data = readings[
                readings["device"] == node
            ].copy()

            if data.empty:
                st.warning("Waiting for data")
                continue

            latest = data.iloc[0]

            online = (
                time.time() - latest["received"] < 5
            )

            if online:
                st.success("DEVICE ONLINE")
            else:
                st.warning("DEVICE OFFLINE / STALE")

            a, b = st.columns(2)

            a.metric(
                "Acceleration",
                f'{latest["accel"]:.2f} g'
            )

            b.metric(
                "Gyroscope",
                f'{latest["gyro"]:.1f} deg/s'
            )

            if not online:

                st.warning("Current state unavailable")

            elif latest["state"] == "POSSIBLE_FALL":

                st.error("POSSIBLE FALL DETECTED!")

            elif latest["state"] == "VERIFY":

                st.warning("Checking possible fall")

            else:

                st.success("NORMAL")

            data["time"] = pd.to_datetime(
                data["received"],
                unit="s",
                utc=True
            )

            data = data.sort_values("time")

            st.write("Acceleration history")

            st.line_chart(
                data.set_index("time")["accel"]
            )

            st.write("Gyroscope history")

            st.line_chart(
                data.set_index("time")["gyro"]
            )

    st.subheader("Fall Event History")

    if events.empty:

        st.info("No fall events recorded")

    else:

        events["timestamp_utc"] = pd.to_datetime(
            events["received"],
            unit="s",
            utc=True
        )

        st.dataframe(
            events[[
                "timestamp_utc",
                "device",
                "event_id",
                "state",
                "accel",
                "gyro"
            ]],
            hide_index=True
        )

        st.download_button(
            "Download Fall Events",
            events.to_csv(index=False),
            "fall_events.csv",
            "text/csv"
        )

    st.download_button(
        "Download Recent Sensor Data",
        readings.to_csv(index=False),
        "telemetry.csv",
        "text/csv"
    )


dashboard()