#!/bin/bash
# (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
# SPDX-License-Identifier: Apache-2.0

function deadlock_check_based_log() {
    cd /deploy/cube_node/cubenet_deploy_agent/log/

    # Extract p:X/t:Y patterns containing OnConnect from all cubenet.[1-10].log files and deduplicate
    for i in $(grep "OnConnect" cubenet.[1-10].log | grep -o "p:[0-9]*/t:[0-9]*" | sort | uniq); do
        # Extract tid (t:Y part)
        tid=$(echo "$i" | awk -F: '{print $3}')
    
        # Find cubenet*.log files sorted by modification time descending, find first file containing tid
        find ./ -type f -name "cubenet*.log" -exec stat --format "%Y %n" {} + | sort -nr | awk '{print $2}' | \
        while read -r file; do
            if grep -q "$tid" "$file"; then
                echo "Found in $file"
                # Extract timestamp from last line matching tid (format: YYYY-MM-DD HH:MM:SS.mmm)
                # log_time=$(grep "$tid" "$file" | tail -1 | grep -oE '[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\.[0-9]{3}')
                given_time=$(grep "$tid" "$file" | tail -1 |awk -F ']' '{print $1}' |awk -F '[' '{print $2}')
    
                if [ -n "$given_time" ]; then
                    # Get current time in real-time (CDT)
                    current_time=$(date +%s)
                    current_time_str=$(date "+%Y-%m-%d %H:%M:%S %Z")
    
                    # Remove milliseconds part
                    given_time_base=$(echo "$given_time" | sed 's/:[0-9]\{3\}$//')
                    given_time_ms=$(echo "$given_time" | sed 's/.*:\([0-9]\{3\}\)$/\1/')
    
                    # Convert to Unix timestamp (CST)
                    given_time_seconds=$(date -d "$given_time_base CST" +%s)
    
                    # Calculate time difference in seconds
                    diff_seconds=$((current_time - given_time_seconds))
    
                    # Add millisecond difference (converted to seconds)
                    ms_diff=$(echo "0.$given_time_ms" | bc)
    
                    # Total difference
                    total_diff=$(echo "$diff_seconds + $ms_diff" | bc)
    
                    # Absolute value
                    abs_total_diff=$(echo "$total_diff" | bc -l | sed 's/^-//')
    
    
                    echo "Given time: $given_time"
                    echo "Current time: $current_time_str"
                    echo "Time difference: $abs_total_diff seconds"
                    # Check if exceeds 300 seconds
                    if (( $(echo "$abs_total_diff > 300" | bc -l) )); then
                        echo "Error: Time difference ($abs_total_diff seconds) exceeds 300 seconds, deadlock_happened"
                    else
                        echo "no_deadlock"
                    fi
    
                else
                    echo "No valid timestamp found in $file"
                fi
                exit 0  # Exit while loop after finding match
            fi
        done || echo "No matches found for '$tid' in cubenet*.log files"
    
        echo  # Print empty line after each loop iteration
    done
}


function deadlock_check_based_admin() {
    framework_json_file="./deploy/conf/framework.json"
    # Check if framework.json file exists
    if [ ! -f $framework_json_file ]; then
      echo "Error: $framework_json_file does not exist"
      exit 1
    fi

    # Use jq to parse JSON file and loop through nodes
    # Ensure jq is installed (JSON processor)
    if ! command -v jq &> /dev/null; then
      echo "Error: jq is not installed. Please install jq to parse JSON."
      exit 1
    fi

    # # Extract ip and admin_port from nodes, compose URL and call curl
    # jq -r '.default.nodes[] | "http://\(.ip):\(.admin_port)"' $framework_json_file | while read -r url; do
    #   echo "Pinging $url/api/ping"
    #   curl -s -o /dev/null -w "%{http_code}\n" "$url/api/ping"
    # done


    NODE_NAME=$1
    if [ -z "$NODE_NAME" ]; then
      echo "Error: empty NODE_NAME"
      exit 1
    fi

    # Use jq to extract ip and admin_port for the given node
    url=$(jq -r ".default.nodes.\"$NODE_NAME\" | select(. != null) | \"http://\(.ip):\(.admin_port)/api/query\"" $framework_json_file)
    echo $url

    # Check if RESULT is empty (node not found)
    if [ -z "$url" ]; then
      echo "Error: Node $NODE_NAME not found in $framework_json_file"
      exit 1
    fi

    # Perform curl request and capture HTTP status code and response
    HTTP_CODE=$(curl -s -o response.json -w "%{http_code}" -X POST -H "Content-Type: application/json" -d '{"request": {"command": "GetAliveCheckInfo", "args": {}}}' "$url")
    
    # Output the HTTP status code
    echo "HTTP Status Code: $HTTP_CODE"
    
    # Assign boolean based on HTTP status code (e.g., 200 is success)
    is_success=false
    if [ "$HTTP_CODE" -eq 200 ]; then
      is_success=true
    fi
    
    # Use if to evaluate the boolean
    if [ "$is_success" = true ]; then
      echo "Request was successful"
    else
      echo "Request failed with status code $HTTP_CODE"
      exit 1
    fi
    
    # Parse the response to check if status is "ok"
    RESPONSE_STATUS=$(jq -r '.response.status' response.json 2>/dev/null)
    if [ "$RESPONSE_STATUS" = "ok" ]; then
      echo "Response status is ok"
      # Convert response to JSON string
      JSON_STRING=$(jq -c . response.json)
      echo "Response JSON string: $JSON_STRING"
    else
      echo "Response status is not ok or response is invalid"
    fi
    
    # Clean up temporary response file
    rm -f response.json

}


function main {
  typeset cmd=$1
  shift 1
  $cmd $@
}
main $@